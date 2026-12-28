// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_EXE_SEARCH_CLI_HPP_
#define TYR_EXE_SEARCH_CLI_HPP_

#include "arguments.hpp"

#include <argparse/argparse.hpp>
#include <chrono>
#include <concepts>
#include <exception>
#include <fmt/ostream.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <tyr/formalism/formatter.hpp>
#include <tyr/formalism/planning/formatter.hpp>
#include <tyr/formalism/planning/parser.hpp>
#include <tyr/formalism/repository.hpp>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/environments/deterministic/algorithms/distributed.hpp>
#include <tyr/planning/environments/deterministic/algorithms/search_budget.hpp>
#include <tyr/planning/environments/deterministic/algorithms/statistics.hpp>
#include <tyr/planning/environments/deterministic/algorithms/utils.hpp>
#include <tyr/planning/heuristics/blind.hpp>
#include <tyr/planning/heuristics/goal_count.hpp>
#include <tyr/planning/heuristics/heuristic.hpp>
#include <tyr/planning/heuristics/landmark_count.hpp>
#include <tyr/planning/heuristics/lmcut.hpp>
#include <tyr/planning/heuristics/rpg_add.hpp>
#include <tyr/planning/heuristics/rpg_ff.hpp>
#include <tyr/planning/heuristics/rpg_max.hpp>
#include <tyr/planning/states/storages/ground/state_layout.hpp>
#include <tyr/planning/successors/successor_generator.hpp>
#include <tyr/planning/tasks/ground/task.hpp>
#include <tyr/planning/tasks/lifted/task.hpp>
#include <tyr/planning/tasks/lifted/task_grounder_decl.hpp>
#include <urd/config.hpp>
#include <yggdrasil/core/chrono.hpp>
#include <yggdrasil/core/memory.hpp>

/// What the search executables share beside their arguments (arguments.hpp): task parsing (lifted, or ground with -G), heuristics,
/// plan and statistics output. Each executable adds its own arguments and sets its algorithm's options.
namespace tyr::cli
{

/// The objects a search runs on.
template<TaskKind Kind>
struct Search
{
    planning::TaskPtr<Kind> task;
    planning::AxiomEvaluatorPtr<Kind> axiom_evaluator {};
    planning::StateRepositoryPtr<Kind> state_repository {};
    planning::SuccessorGeneratorPtr<Kind> successor_generator {};
    /// None in a search without one: a search with one sets it before it starts.
    planning::HeuristicPtr<Kind> heuristic {};
};

template<TaskKind Kind>
planning::HeuristicPtr<Kind> make_heuristic(const HeuristicSearchArguments& arguments, const Search<Kind>& search)
{
    const auto& type = arguments.heuristic_type;
    const auto cost_mode = arguments.heuristic_cost_mode;
    const auto split_rules = !arguments.disable_rule_splitting;
    const auto positive_normal_form = planning::default_positive_normal_form<Kind> && !arguments.disable_positive_normal_form;
    if (type == "blind")
        return planning::BlindHeuristic<Kind>::create();
    if (type == "goal_count")
        return planning::GoalCountHeuristic<Kind>::create(search.task);
    if (type == "landmark_count")
        return planning::LandmarkCountHeuristic<Kind>::create(search.task, positive_normal_form);
    if (type == "rpg_add")
        return planning::AddRPGHeuristic<Kind>::create(search.task, cost_mode, split_rules, positive_normal_form);
    if (type == "rpg_max")
        return planning::MaxRPGHeuristic<Kind>::create(search.task, cost_mode, split_rules, positive_normal_form);
    if (type == "rpg_ff")
        return planning::FFRPGHeuristic<Kind>::create(search.task, cost_mode, split_rules, positive_normal_form);
    if (type == "lmcut")
        return planning::LMCutHeuristic<Kind>::create(search.task, cost_mode, positive_normal_form);
    throw std::invalid_argument("The heuristic is not implemented.");
}

inline planning::SearchBudget search_budget(const Arguments& arguments)
{
    auto budget = planning::SearchBudget {};
    if (arguments.max_time)
        budget.max_time = std::chrono::seconds(*arguments.max_time);
    return budget;
}

/// Sets the options every search algorithm shares.
template<typename Options>
void set_common_options(Options& options, const Arguments& arguments)
{
    options.random_seed = arguments.random_seed;
    options.num_shared_search_workers = arguments.num_shared_search_workers;
    options.num_distributed_search_workers = arguments.num_distributed_search_workers;
    options.state_ownership = arguments.state_ownership == "shared" ? planning::StateOwnership::SHARED : planning::StateOwnership::DISTRIBUTED;
    options.dist_hash_mode = planning::DistHashMode::RANDOM;  // the only choice
    options.shuffle_successors = arguments.shuffle_successors;
    options.search_budget = search_budget(arguments);
}

/// Builds the search objects for task (parsed and, with -G, ground since start), runs solve(search, arguments) -> SearchResult<Kind>, and writes the plan and
/// statistics.
template<TaskKind Kind, typename Solve>
int run_search(const Arguments& arguments, std::chrono::steady_clock::time_point start, planning::TaskPtr<Kind> task, Solve& solve)
{
    auto search = Search<Kind> { std::move(task) };
    search.axiom_evaluator = planning::AxiomEvaluator<Kind>::create(search.task);
    search.state_repository = planning::StateRepository<Kind>::create(search.task);
    search.successor_generator = planning::SuccessorGenerator<Kind>::create(search.task);

    // Before the search and flushed, so that one that runs out of memory or is killed at a time limit reports it, too.
    if (arguments.reports)
    {
        if constexpr (std::same_as<Kind, GroundTag>)
            fmt::print(std::cout, "{}\n", planning::StateLayout<GroundTag>(*search.task));
        const auto time = std::chrono::steady_clock::now() - start;
        fmt::print(std::cout,
                   "[Task] Peak memory usage before search: {} bytes\n"
                   "[Task] Time before search: {} ms ({} ns)\n",
                   ygg::peak_memory_usage_in_bytes(),
                   ygg::to_ms(time),
                   ygg::to_ns(time));
        std::cout << std::flush;
    }

    const planning::SearchResult<Kind> result = solve(search, arguments);
    if (!arguments.reports)
        return 0;
    fmt::print(std::cout, "{}\n", result);
    fmt::print(std::cout, "{}\n", planning::WorkerStatistics { result.worker_utilization(), result.worker_statistics });

    if (result.status == planning::SearchStatus::SOLVED)
    {
        auto plan_file = std::ofstream(arguments.plan_filepath);
        if (!plan_file.is_open())
        {
            std::cerr << "Error opening file!" << '\n';
            return 1;
        }
        URD_ASSUME(result.plan.has_value());
        fmt::print(plan_file, "{}", *result.plan);
    }

    if (arguments.verbosity >= 1)
    {
        fmt::print(std::cout, "{}\n", *search.successor_generator);
        fmt::print(std::cout, "{}\n", *search.axiom_evaluator);
        if (search.heuristic)
            fmt::print(std::cout, "{}\n", *search.heuristic);
    }

    fmt::print(std::cout, "{}\n", *search.task->repository());
    fmt::print(std::cout, "{}\n", *search.state_repository);
    return 0;
}

/// The whole executable: program has its own arguments added; print_inputs prints them; solve is a generic lambda
/// []<TaskKind Kind>(Search<Kind>&, const Arguments&) -> SearchResult<Kind> that sets the algorithm's options and runs it.
template<typename PrintInputs, typename Solve>
int run(int argc, char** argv, argparse::ArgumentParser& program, PrintInputs print_inputs, Solve solve)
{
    try
    {
        try
        {
            program.parse_args(argc, argv);
        }
        catch (const std::runtime_error& err)
        {
            std::cerr << err.what() << "\n";
            std::cerr << program;
            return 1;
        }

        const auto arguments = Arguments(program);
        if (arguments.num_shared_search_workers == 0 || arguments.num_distributed_search_workers == 0)
        {
            std::cerr << "--num-shared-search-workers and --num-distributed-search-workers must be greater than zero." << '\n';
            return 1;
        }

        auto exit_code = 0;
        auto total_time = std::chrono::nanoseconds { 0 };
        {
            auto stop_watch = ygg::StopwatchScope(total_time);
            const auto start = std::chrono::steady_clock::now();

            if (arguments.reports)
            {
                fmt::print(std::cout, "{}\n", arguments);
                print_inputs();
            }

            auto parser_options = loki::semantic::ParserOptions();
            auto parser = formalism::Parser(arguments.domain_filepath, parser_options);
            auto domain = parser.formalism_domain();
            auto lifted_task = planning::Task<LiftedTag>::create(parser.parse_task(arguments.problem_filepath));

            if (arguments.verbosity > 1)
            {
                fmt::print(std::cout, "{}\n", domain);
                fmt::print(std::cout, "{}\n", *lifted_task);
            }

            if (!arguments.instantiate_ground_task)
            {
                exit_code = run_search(arguments, start, std::move(lifted_task), solve);
            }
            else
            {
                auto ground_task_instantiation_options = planning::GroundTaskInstantiationOptions();
                ground_task_instantiation_options.disable_invariant_synthesis = arguments.disable_invariant_synthesis;
                ground_task_instantiation_options.disable_goal_relevance = arguments.disable_goal_relevance;
                auto ground_task_instantiation_result = lifted_task->instantiate_ground_task(ground_task_instantiation_options);

                if (ground_task_instantiation_result.status == planning::GroundTaskInstantiationStatus::PROVEN_UNSOLVABLE)
                {
                    if (arguments.reports)
                        std::cout << "[TaskGrounder] Task is unsolvable!" << '\n';
                }
                else if (ground_task_instantiation_result.status == planning::GroundTaskInstantiationStatus::SUCCESS)
                    exit_code = run_search(arguments, start, ground_task_instantiation_result.task, solve);
            }
        }
        if (exit_code != 0 || !arguments.reports)
            return exit_code;

        fmt::print(std::cout,
                   "[Total] Peak memory usage: {} bytes\n"
                   "[Total] Total time: {} ms ({} ns)\n",
                   ygg::peak_memory_usage_in_bytes(),
                   ygg::to_ms(total_time),
                   ygg::to_ns(total_time));
        return 0;
    }
    catch (const std::exception& err)
    {
        std::cerr << err.what() << "\n";
        return 1;
    }
}

}

#endif
