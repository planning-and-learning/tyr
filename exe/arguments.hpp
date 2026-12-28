// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_EXE_ARGUMENTS_HPP_
#define TYR_EXE_ARGUMENTS_HPP_

#include <argparse/argparse.hpp>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <optional>
#include <string>
#include <string_view>
#include <tyr/declarations.hpp>
#include <tyr/planning/environments/deterministic/algorithms/distributed.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

/// The arguments that the search executables share: their declaration, their values and how these are written.
namespace tyr::cli
{

/// What every search executable takes.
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
    program.add_argument("--max-time").scan<'u', uint64_t>().help("The search time limit in seconds; the search then stops with OUT_OF_TIME.");
    program.add_argument("-V", "--verbosity")
        .default_value(static_cast<size_t>(1))
        .scan<'u', size_t>()
        .help("The verbosity level. Defaults to minimal amount of debug output.");
}

/// What a search with a heuristic takes in addition.
inline void add_heuristic_search_arguments(argparse::ArgumentParser& program)
{
    program.add_argument("--disable-rule-splitting")
        .default_value(false)
        .implicit_value(true)
        .help("Keep the action rules of hmax, hadd and FF as translated instead of projecting away variables that only some preconditions use.");
    program.add_argument("--disable-positive-normal-form")
        .default_value(false)
        .implicit_value(true)
        .help("Ignore negated and derived conditions in the relaxation of hmax, hadd, FF and LM-cut, as lifted search always does.");
    program.add_argument("-H", "--heuristic-type")
        .default_value("blind")
        .choices("blind", "goal_count", "landmark_count", "rpg_max", "rpg_add", "rpg_ff", "lmcut");
    program.add_argument("--heuristic-cost-type").default_value("unit").choices("unit", "general", "general_plus_one");
    program.add_argument("--search-cost-type").default_value("general").choices("unit", "general");
}

/// The values of add_common_arguments.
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
        max_time(program.present<uint64_t>("--max-time")),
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
    /// In seconds.
    std::optional<uint64_t> max_time;
    /// Whether this process prints and writes the plan: of a distributed search's, which all run the same, the first.
    bool reports;
    size_t verbosity;
};

/// The verbosity of a search that runs `depth` searches inside the executable's own: each reports a level later.
inline size_t nested_verbosity(const Arguments& arguments, size_t depth) { return arguments.verbosity > depth ? arguments.verbosity - depth : 0; }

/// The text of a limit, "none" where there is none.
template<typename T>
std::string or_none(const std::optional<T>& limit)
{ return limit ? fmt::format("{}", *limit) : "none"; }

inline CostMode parse_cost_mode(std::string_view name)
{ return name == "unit" ? CostMode::UNIT : name == "general" ? CostMode::GENERAL : CostMode::GENERAL_PLUS_ONE; }

/// The values of add_heuristic_search_arguments.
struct HeuristicSearchArguments
{
    explicit HeuristicSearchArguments(const argparse::ArgumentParser& program) :
        disable_rule_splitting(program.get<bool>("--disable-rule-splitting")),
        disable_positive_normal_form(program.get<bool>("--disable-positive-normal-form")),
        heuristic_type(program.get<std::string>("--heuristic-type")),
        heuristic_cost_mode(parse_cost_mode(program.get<std::string>("--heuristic-cost-type"))),
        search_cost_mode(parse_cost_mode(program.get<std::string>("--search-cost-type")))
    {
    }

    bool disable_rule_splitting;
    bool disable_positive_normal_form;
    std::string heuristic_type;
    CostMode heuristic_cost_mode;
    CostMode search_cost_mode;
};

}

/// What the search runs with, a line per argument.
template<>
struct fmt::formatter<tyr::cli::Arguments, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::cli::Arguments& value, fmt::format_context& ctx) const
    {
        return fmt::format_to(ctx.out(),
                              "[INPUT] Domain filepath: {}\n"
                              "[INPUT] Problem filepath: {}\n"
                              "[INPUT] Plan filepath: {}\n"
                              "[INPUT] Num shared search workers: {}\n"
                              "[INPUT] Num distributed search workers: {}\n"
                              "[INPUT] State ownership: {}\n"
                              "[INPUT] Distribution hash mode: {}\n"
                              "[INPUT] Random seed: {}\n"
                              "[INPUT] Shuffle successors: {:d}\n"
                              "[INPUT] Instantiate ground task: {:d}\n"
                              "[INPUT] Disable invariant synthesis: {:d}\n"
                              "[INPUT] Disable goal relevance: {:d}\n"
                              "[INPUT] Max time in seconds: {}\n"
                              "[INPUT] Verbosity: {}",
                              value.domain_filepath,
                              value.problem_filepath,
                              value.plan_filepath,
                              value.num_shared_search_workers,
                              value.num_distributed_search_workers,
                              value.state_ownership,
                              value.dist_hash_mode,
                              value.random_seed,
                              value.shuffle_successors,
                              value.instantiate_ground_task,
                              value.disable_invariant_synthesis,
                              value.disable_goal_relevance,
                              tyr::cli::or_none(value.max_time),
                              value.verbosity);
    }
};

template<>
struct fmt::formatter<tyr::cli::HeuristicSearchArguments, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::cli::HeuristicSearchArguments& value, fmt::format_context& ctx) const
    {
        const auto cost_type = [](tyr::CostMode mode)
        {
            return mode == tyr::CostMode::UNIT ? "unit" : mode == tyr::CostMode::GENERAL ? "general" : "general_plus_one";
        };
        return fmt::format_to(ctx.out(),
                              "[INPUT] Disable rule splitting: {:d}\n"
                              "[INPUT] Disable positive normal form: {:d}\n"
                              "[INPUT] Heuristic type: {}\n"
                              "[INPUT] Heuristic cost type: {}\n"
                              "[INPUT] Search cost type: {}",
                              value.disable_rule_splitting,
                              value.disable_positive_normal_form,
                              value.heuristic_type,
                              cost_type(value.heuristic_cost_mode),
                              cost_type(value.search_cost_mode));
    }
};

#endif
