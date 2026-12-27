// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_EXE_SEARCH_CLI_HPP_
#define TYR_EXE_SEARCH_CLI_HPP_

#include <argparse/argparse.hpp>
#include <chrono>
#include <climits>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fmt/ostream.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <tyr/formalism/planning/formatter.hpp>
#include <tyr/formalism/planning/parser.hpp>
#include <tyr/formalism/repository.hpp>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/environments/deterministic/algorithms/distributed.hpp>
#include <tyr/planning/environments/deterministic/algorithms/utils.hpp>
#include <tyr/planning/heuristics/blind.hpp>
#include <tyr/planning/heuristics/goal_count.hpp>
#include <tyr/planning/heuristics/heuristic.hpp>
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

/// The command line shared by the search executables: arguments, task parsing (lifted, or ground with -G), heuristics,
/// plan and statistics output. Each executable adds its own arguments and sets its algorithm's options.
namespace tyr::cli
{

/// What every search executable reads from its command line.
struct Arguments
{
    explicit Arguments(const argparse::ArgumentParser& program) :
        domain_filepath(program.get<std::string>("--domain-filepath")),
        problem_filepath(program.get<std::string>("--problem-filepath")),
        plan_filepath(program.get<std::string>("--plan-filepath")),
        num_shared_search_workers(program.get<std::size_t>("--num-shared-search-workers")),
        num_distributed_search_workers(program.get<std::size_t>("--num-distributed-search-workers")),
        state_ownership(program.get<std::string>("--state-ownership")),
        dist_hash_mode(program.get<std::string>("--dist-hash-mode")),
        random_seed(program.get<uint64_t>("--random-seed")),
        shuffle_successors(program.get<bool>("--shuffle-successors")),
        instantiate_ground_task(program.get<bool>("--instantiate-ground-task")),
        disable_invariant_synthesis(program.get<bool>("--disable-invariant-synthesis")),
        disable_goal_relevance(program.get<bool>("--disable-goal-relevance")),
        disable_rule_splitting(program.get<bool>("--disable-rule-splitting")),
        heuristic_type(program.get<std::string>("--heuristic-type")),
        heuristic_cost_mode(program.get<std::string>("--heuristic-cost-type") == "unit" ? CostMode::UNIT : CostMode::GENERAL),
        search_cost_mode(program.get<std::string>("--search-cost-type") == "unit" ? CostMode::UNIT : CostMode::GENERAL),
        reports(num_distributed_search_workers <= 1 || planning::distributed_rank() == 0),
        verbosity(reports ? program.get<size_t>("--verbosity") : 0)
    {
    }

    std::string domain_filepath;
    std::string problem_filepath;
    std::string plan_filepath;
    std::size_t num_shared_search_workers;
    std::size_t num_distributed_search_workers;
    std::string state_ownership;
    std::string dist_hash_mode;
    uint64_t random_seed;
    bool shuffle_successors;
    bool instantiate_ground_task;
    bool disable_invariant_synthesis;
    bool disable_goal_relevance;
    bool disable_rule_splitting;
    std::string heuristic_type;
    CostMode heuristic_cost_mode;
    CostMode search_cost_mode;
    /// Whether this process prints and writes the plan: of a distributed search's, which all run the same, the first.
    bool reports;
    size_t verbosity;
};

/// The objects a search runs on.
template<TaskKind Kind>
struct Search
{
    planning::TaskPtr<Kind> task;
    planning::AxiomEvaluatorPtr<Kind> axiom_evaluator {};
    planning::StateRepositoryPtr<Kind> state_repository {};
    planning::SuccessorGeneratorPtr<Kind> successor_generator {};
    planning::HeuristicPtr<Kind> heuristic {};
};

inline void add_common_arguments(argparse::ArgumentParser& program)
{
    program.add_argument("-D", "--domain-filepath").required().help("The path to the PDDL domain file.");
    program.add_argument("-P", "--problem-filepath").required().help("The path to the PDDL problem file.");
    program.add_argument("-O", "--plan-filepath").default_value(std::string("plan.out")).help("The path to the output plan file.");
    program.add_argument("-M", "--num-shared-search-workers")
        .default_value(static_cast<size_t>(1))
        .scan<'u', size_t>()
        .help("The number of search threads in each process.");
    program.add_argument("--num-distributed-search-workers")
        .default_value(static_cast<size_t>(1))
        .scan<'u', size_t>()
        .help("The number of processes (start them with mpiexec -n <the same number>).");
    program.add_argument("--state-ownership")
        .default_value(std::string("distributed"))
        .choices("distributed", "shared")
        .help("How parallel search workers hold states: hash-distributed among the workers, or in one shared storage.");
    program.add_argument("--dist-hash-mode")
        .default_value(std::string("random"))
        .choices("random")
        .help("The state hash used by hash-distributed parallel search.");
    program.add_argument("-R", "--random-seed").default_value(static_cast<uint64_t>(0)).scan<'u', uint64_t>().help("The random seed.");
    program.add_argument("-S", "--shuffle-successors").default_value(false).implicit_value(true).help("Enable shuffling the successors.");
    program.add_argument("-G", "--instantiate-ground-task")
        .default_value(false)
        .implicit_value(true)
        .help("Enable instantiating the ground task before search.");
    program.add_argument("--disable-invariant-synthesis")
        .default_value(false)
        .implicit_value(true)
        .help("Disable invariant synthesis during ground task instantiation.");
    program.add_argument("--disable-goal-relevance")
        .default_value(false)
        .implicit_value(true)
        .help("Keep what cannot influence the goal during ground task instantiation.");
    program.add_argument("--disable-rule-splitting")
        .default_value(false)
        .implicit_value(true)
        .help("Keep the action rules of hmax, hadd and FF as translated instead of projecting away variables that only some preconditions use.");
    program.add_argument("-H", "--heuristic-type").default_value("blind").choices("blind", "goal_count", "rpg_max", "rpg_add", "rpg_ff", "lmcut");
    program.add_argument("--heuristic-cost-type").default_value("unit").choices("unit", "general");
    program.add_argument("--search-cost-type").default_value("general").choices("unit", "general");
    program.add_argument("-V", "--verbosity")
        .default_value(static_cast<size_t>(1))
        .scan<'u', size_t>()
        .help("The verbosity level. Defaults to minimal amount of debug output.");
}

template<TaskKind Kind>
planning::HeuristicPtr<Kind> make_heuristic(const Arguments& arguments, const Search<Kind>& search)
{
    const auto& type = arguments.heuristic_type;
    const auto cost_mode = arguments.heuristic_cost_mode;
    const auto split_rules = !arguments.disable_rule_splitting;
    if (type == "blind")
        return planning::BlindHeuristic<Kind>::create();
    if (type == "goal_count")
        return planning::GoalCountHeuristic<Kind>::create(search.task);
    if (type == "rpg_add")
        return planning::AddRPGHeuristic<Kind>::create(search.task, cost_mode, split_rules);
    if (type == "rpg_max")
        return planning::MaxRPGHeuristic<Kind>::create(search.task, cost_mode, split_rules);
    if (type == "rpg_ff")
        return planning::FFRPGHeuristic<Kind>::create(search.task, cost_mode, split_rules);
    if (type == "lmcut")
        return planning::LMCutHeuristic<Kind>::create(search.task, cost_mode);
    throw std::invalid_argument("The heuristic is not implemented.");
}

/// Sets the options every search algorithm shares.
template<typename Options>
void set_common_options(Options& options, const Arguments& arguments)
{
    options.cost_mode = arguments.search_cost_mode;
    options.random_seed = arguments.random_seed;
    options.num_shared_search_workers = arguments.num_shared_search_workers;
    options.num_distributed_search_workers = arguments.num_distributed_search_workers;
    options.state_ownership = arguments.state_ownership == "shared" ? planning::StateOwnership::SHARED : planning::StateOwnership::DISTRIBUTED;
    options.dist_hash_mode = planning::DistHashMode::RANDOM;  // the only choice
    options.shuffle_successors = arguments.shuffle_successors;
}

inline void print_summary(const formalism::Repository& repository, const planning::Statistics& statistics)
{
    std::cout << "[Total] Number of objects: " << repository.size<formalism::Object>() << '\n';
    std::cout << "[Total] Number of fluent atoms: " << repository.size<formalism::Atom<GroundTag, formalism::FluentTag>>() << '\n';
    std::cout << "[Total] Number of derived atoms: " << repository.size<formalism::Atom<GroundTag, formalism::DerivedTag>>() << '\n';
    std::cout << "[Total] Number of fluent fterms: " << repository.size<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>() << '\n';
    std::cout << "[Total] Action bindings memory usage: " << statistics.action_bindings_memory_usage() << " bytes" << '\n';
    std::cout << "[Total] Predicate bindings memory usage: " << statistics.predicate_bindings_memory_usage() << " bytes" << '\n';
    std::cout << "[Total] Axiom bindings memory usage: " << statistics.axiom_bindings_memory_usage() << " bytes" << '\n';
    std::cout << "[Total] Function bindings memory usage: " << statistics.function_bindings_memory_usage() << " bytes" << '\n';
}

/// The bits of each component of a ground task's states, stored dense: one per static atom (the same in every state, so kept
/// once), what its values need per fluent variable, one per derived atom, and a whole number per numeric variable.
inline void print_state_component_bits(const planning::Task<GroundTag>& task)
{
    const auto layout = planning::StateLayout<GroundTag>(task);
    fmt::print(std::cout, "[Task] Number of fluent variables: {}\n", layout.fluent_infos.size());
    fmt::print(std::cout, "[Task] Static bits per state: {}\n", task.formalism_task().atoms(formalism::StaticTag {}).size());
    fmt::print(std::cout, "[Task] Fluent bits per state: {}\n", layout.fluent_num_bits);
    fmt::print(std::cout, "[Task] Derived bits per state: {}\n", layout.derived_num_bits);
    fmt::print(std::cout,
               "[Task] Numeric bits per state: {}\n",
               task.repository()->size<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>() * sizeof(ygg::float_t) * CHAR_BIT);
}

template<TaskKind Kind>
void print_search_statistics(const planning::SearchResult<Kind>& result)
{
    fmt::print(std::cout, "[Search] Worker utilization: {}\n", result.worker_utilization());
    for (std::size_t i = 0; i < result.worker_statistics.size(); ++i)
    {
        const auto& worker = result.worker_statistics[i];
        fmt::print(std::cout,
                   "[Search] Worker {}: idle={} ns, expanded={}, generated={}, deadends={}, pruned={}, registered={}, state_storage={} bytes\n",
                   i,
                   ygg::to_ns(worker.idle_time()),
                   worker.num_expanded(),
                   worker.num_generated_successors(),
                   worker.num_deadends(),
                   worker.num_pruned(),
                   worker.num_registered_states(),
                   worker.state_storage_memory_usage());
        fmt::print(std::cout,
                   "[Search] Worker {} communication: generated_candidates={}, transferred_candidates={}\n",
                   i,
                   worker.num_generated_candidates(),
                   worker.num_transferred_candidates());
    }
}

/// Builds the search objects for task, runs solve(search) -> SearchResult<Kind>, and writes the plan and statistics.
template<TaskKind Kind, typename Solve>
int run_search(const Arguments& arguments, planning::TaskPtr<Kind> task, Solve& solve, bool print_component_summaries)
{
    auto search = Search<Kind> { std::move(task) };
    search.axiom_evaluator = planning::AxiomEvaluator<Kind>::create(search.task);
    search.state_repository = planning::StateRepository<Kind>::create(search.task);
    search.successor_generator = planning::SuccessorGenerator<Kind>::create(search.task);
    search.heuristic = make_heuristic(arguments, search);

    // Before the search, so that one that runs out of memory reports it, too.
    if constexpr (std::same_as<Kind, GroundTag>)
        if (arguments.reports)
            print_state_component_bits(*search.task);

    const planning::SearchResult<Kind> result = solve(search);
    if (!arguments.reports)
        return 0;
    print_search_statistics(result);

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

    // The components' statistics (a ground one keeps none).
    if (print_component_summaries)
    {
        search.successor_generator->print_summary(1);
        search.axiom_evaluator->print_summary(1);
    }
    search.heuristic->print_summary(arguments.verbosity);

    print_summary(*search.task->repository(), result.statistics);
    std::cout << (arguments.num_shared_search_workers == 1 ? "[Total] States memory usage: " : "[Total] Retained plan states memory usage: ")
              << search.state_repository->memory_usage() << " bytes" << '\n';
    return 0;
}

/// The whole executable: program has its own arguments added; print_inputs prints them; solve is a generic lambda
/// []<TaskKind Kind>(Search<Kind>&) -> SearchResult<Kind> that sets the algorithm's options and runs it.
template<typename PrintInputs, typename Solve>
int run(int argc, char** argv, argparse::ArgumentParser& program, PrintInputs print_inputs, Solve solve, bool print_component_summaries)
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

            if (arguments.reports)
            {
                std::cout << "[INPUT] Num shared search workers: " << arguments.num_shared_search_workers << '\n';
                std::cout << "[INPUT] Num distributed search workers: " << arguments.num_distributed_search_workers << '\n';
                std::cout << "[INPUT] State ownership: " << arguments.state_ownership << '\n';
                std::cout << "[INPUT] Distribution hash mode: " << arguments.dist_hash_mode << '\n';
                std::cout << "[INPUT] Random seed: " << arguments.random_seed << '\n';
                std::cout << "[INPUT] Shuffle successors: " << arguments.shuffle_successors << '\n';
                std::cout << "[INPUT] Disable rule splitting: " << arguments.disable_rule_splitting << '\n';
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
                exit_code = run_search(arguments, std::move(lifted_task), solve, print_component_summaries);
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
                    exit_code = run_search(arguments, ground_task_instantiation_result.task, solve, print_component_summaries);
            }
        }
        if (exit_code != 0 || !arguments.reports)
            return exit_code;

        std::cout << "[Total] Peak memory usage: " << ygg::peak_memory_usage_in_bytes() << " bytes" << '\n';
        std::cout << "[Total] Total time: " << ygg::to_ms(total_time) << " ms (" << ygg::to_ns(total_time) << " ns)" << '\n';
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
