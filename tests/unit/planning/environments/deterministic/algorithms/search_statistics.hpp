// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_TESTS_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_STATISTICS_HPP_
#define TYR_TESTS_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_STATISTICS_HPP_

#include "planning/parser.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/successors/successor_generator.hpp"

#include <boost/json.hpp>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fmt/format.h>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <ostream>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tyr/planning/environments/deterministic/algorithms/statistics.hpp>
#include <tyr/planning/environments/deterministic/algorithms/utils.hpp>
#include <tyr/planning/environments/deterministic/plans/plan_view.hpp>
#include <tyr/planning/tasks/ground/task.hpp>
#include <tyr/planning/tasks/lifted/task.hpp>
#include <urd/elements/view.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/serialization/json.hpp>
#include <yggdrasil/serialization/json_suite.hpp>

namespace tyr::tests
{

struct PlanStatistics
{
    ygg::float_t cost;
    uint64_t length;
    urd::Sequence<std::string> actions;
};

/// The four event-handler counters a search configuration pins.
struct Counters
{
    uint64_t num_generated_successors;
    uint64_t num_expanded;
    uint64_t num_deadends;
    uint64_t num_pruned;
};

/// Expected outcome of one search configuration: event-handler counters plus an optional plan.
/// Pinning these fixes the exact search trajectory, making them cross-platform determinism regression tests.
struct SearchStatistics
{
    Counters statistics;
    std::optional<PlanStatistics> plan;
};

/// Parse the four counters from an object that carries them inline (returns nullopt when absent).
inline std::optional<Counters> parse_optional_counters(const boost::json::object& object)
{
    if (!object.if_contains("num_generated_successors"))
        return std::nullopt;
    return Counters { boost::json::value_to<uint64_t>(object.at("num_generated_successors")),
                      boost::json::value_to<uint64_t>(object.at("num_expanded")),
                      boost::json::value_to<uint64_t>(object.at("num_deadends")),
                      boost::json::value_to<uint64_t>(object.at("num_pruned")) };
}

inline void expect_counters(const Counters& expected, const planning::Statistics& actual)
{
    EXPECT_EQ(actual.num_generated_successors(), expected.num_generated_successors);
    EXPECT_EQ(actual.num_expanded(), expected.num_expanded);
    EXPECT_EQ(actual.num_deadends(), expected.num_deadends);
    EXPECT_EQ(actual.num_pruned(), expected.num_pruned);
}

inline std::optional<PlanStatistics> parse_optional_plan(const boost::json::object& object)
{
    const auto* value = object.if_contains("plan");
    if (!value)
        return std::nullopt;

    const auto& plan = value->as_object();
    auto actions = urd::Sequence<std::string> {};
    for (const auto& action : ygg::common::as_array(plan, "actions", "plan"))
        actions.push_back(boost::json::value_to<std::string>(action));

    return PlanStatistics { boost::json::value_to<ygg::float_t>(plan.at("cost")), boost::json::value_to<uint64_t>(plan.at("length")), std::move(actions) };
}

inline std::optional<SearchStatistics> parse_optional_statistics(const boost::json::object& object, const char* key)
{
    const auto* value = object.if_contains(key);
    if (!value)
        return std::nullopt;
    const auto& stats = value->as_object();
    return SearchStatistics { parse_optional_counters(stats).value(), parse_optional_plan(stats) };
}

/// The plan's lines as it prints (its formatter: an action's binding, a durative action's start and end marked): what the
/// generator records, Python's str(plan).
template<TaskKind Kind>
urd::Sequence<std::string> plan_actions(const planning::PlanBuilderView<tyr::DeterministicTag, Kind>& plan)
{
    auto result = urd::Sequence<std::string> {};
    const auto text = fmt::format("{}", plan);
    for (const auto line : std::views::split(text, '\n'))
        if (!std::ranges::empty(line))
            result.push_back(std::string(std::ranges::begin(line), std::ranges::end(line)));
    return result;
}

template<TaskKind Kind>
void expect_plan(const PlanStatistics& expected, const std::type_identity_t<planning::PlanBuilderView<tyr::DeterministicTag, Kind>>& actual)
{
    EXPECT_EQ(actual.size(), expected.length);
    EXPECT_DOUBLE_EQ(static_cast<double>(actual.cost()), static_cast<double>(expected.cost));
    EXPECT_EQ(plan_actions(actual), expected.actions);
}

template<TaskKind Kind>
void expect_statistics(const SearchStatistics& expected, const planning::Statistics& actual, const planning::SearchResult<Kind>& result)
{
    expect_counters(expected.statistics, actual);

    ASSERT_EQ(result.plan.has_value(), expected.plan.has_value());
    if (expected.plan)
        expect_plan<Kind>(expected.plan.value(), result.plan.value());
}

inline planning::SearchStatus parse_search_status(const std::string& status)
{
    if (status == "SOLVED")
        return planning::SearchStatus::SOLVED;
    if (status == "EXHAUSTED")
        return planning::SearchStatus::EXHAUSTED;
    if (status == "CYCLE")
        return planning::SearchStatus::CYCLE;
    if (status == "UNSOLVABLE")
        return planning::SearchStatus::UNSOLVABLE;
    if (status == "OUT_OF_TIME")
        return planning::SearchStatus::OUT_OF_TIME;
    if (status == "OUT_OF_STATES")
        return planning::SearchStatus::OUT_OF_STATES;
    if (status == "FAILED")
        return planning::SearchStatus::FAILED;
    if (status == "IN_PROGRESS")
        return planning::SearchStatus::IN_PROGRESS;

    throw std::runtime_error("parse_search_status(...): unknown search status: " + status);
}

/// What a parallel configuration ("<key>_parallel") pins: a parallel search's trajectory varies from run to run, so
/// only its status and, where the search guarantees it, an optimal plan's cost or a shortest plan's length.
struct ParallelExpectation
{
    planning::SearchStatus status;
    std::optional<ygg::float_t> plan_cost;
    std::optional<uint64_t> plan_length;
};

/// The workers a parallel configuration runs with (the generator's PARALLEL_SEARCH_WORKERS).
inline constexpr size_t parallel_search_workers = 4;

/// `key` without its "_parallel" suffix, and whether it had one.
inline std::pair<std::string, bool> parse_parallel_key(const std::string& key)
{
    constexpr auto suffix = std::string_view("_parallel");
    if (key.ends_with(suffix))
        return { key.substr(0, key.size() - suffix.size()), true };
    return { key, false };
}

template<TaskKind Kind>
void expect_parallel(const ParallelExpectation& expected, const planning::SearchResult<Kind>& result)
{
    EXPECT_EQ(result.status, expected.status);
    ASSERT_EQ(result.plan.has_value(), expected.status == planning::SearchStatus::SOLVED);
    if (!result.plan)
        return;
    if (expected.plan_cost)
    {
        EXPECT_DOUBLE_EQ(static_cast<double>(result.plan->cost()), static_cast<double>(*expected.plan_cost));
    }
    if (expected.plan_length)
    {
        EXPECT_EQ(result.plan->size(), *expected.plan_length);
    }
}

/// One fixture case: expected statistics per configuration key. Split fixtures use "default"
/// for heuristic-free searches and keys such as "hmax_unit" otherwise; any case key whose
/// object value holds a "num_generated_successors" member is parsed as a configuration.
struct SearchCase
{
    std::string name;
    std::filesystem::path domain_file;
    std::filesystem::path task_file;
    urd::Sequence<std::pair<std::string, SearchStatistics>> configs;
    urd::Sequence<std::pair<std::string, ParallelExpectation>> parallel_configs;
    ygg::float_t weight = 1;  ///< Weighted A*'s, the suite's.
};

inline void PrintTo(const SearchCase& test_case, std::ostream* os) { *os << test_case.name << " (" << test_case.task_file << ")"; }

inline SearchCase parse_search_case(const boost::json::object& object)
{
    auto result = SearchCase { ygg::common::as_string(object, "name", "case"),
                               ygg::common::resolve_path(std::filesystem::path(BENCHMARKS_DIR), ygg::common::as_string(object, "domain_file", "case")),
                               ygg::common::resolve_path(std::filesystem::path(BENCHMARKS_DIR), ygg::common::as_string(object, "task_file", "case")),
                               {},
                               {} };
    for (const auto& [key, value] : object)
    {
        if (!value.is_object())
            continue;
        const auto& config = value.as_object();
        if (config.if_contains("num_generated_successors"))
            result.configs.emplace_back(std::string(key), parse_optional_statistics(object, std::string(key).c_str()).value());
        else if (const auto status = ygg::common::find_string(config, "status", "config"))
            result.parallel_configs.emplace_back(std::string(key),
                                                 ParallelExpectation { parse_search_status(*status),
                                                                       config.if_contains("plan_cost") ?
                                                                           std::optional(boost::json::value_to<ygg::float_t>(config.at("plan_cost"))) :
                                                                           std::nullopt,
                                                                       ygg::common::find_uint_t(config, "plan_length", "config") });
    }
    return result;
}

inline urd::Sequence<SearchCase> load_search_cases(const std::filesystem::path& fixture)
{
    const auto suite = ygg::common::load_json_file(ygg::common::root_path() / fixture);
    const auto& suite_object = ygg::common::as_object(suite, "suite");
    auto result = urd::Sequence<SearchCase> {};
    for (const auto& case_value : ygg::common::as_array(suite_object, "cases", "suite"))
    {
        result.push_back(parse_search_case(ygg::common::as_object(case_value, "case")));
        if (const auto* weight = suite_object.if_contains("weight"))
            result.back().weight = boost::json::value_to<ygg::float_t>(*weight);
    }
    return result;
}

template<TaskKind Kind>
struct SearchContext
{
    planning::TaskPtr<Kind> task;
    planning::StateRepositoryPtr<Kind> state_repository;
    planning::AxiomEvaluatorPtr<Kind> axiom_evaluator;
    planning::SuccessorGeneratorPtr<Kind> successor_generator;
    std::shared_ptr<planning::Environment<tyr::DeterministicTag, Kind>> environment;
};

template<TaskKind Kind>
SearchContext<Kind> create_search_context(const std::filesystem::path& domain_file, const std::filesystem::path& task_file)
{
    auto lifted_task = planning::Task<LiftedTag>::create(make_test_parser(domain_file).parse_task(task_file));

    auto task = planning::TaskPtr<Kind> {};
    if constexpr (std::is_same_v<Kind, LiftedTag>)
        task = std::move(lifted_task);
    else
        task = lifted_task->instantiate_ground_task({ .disable_goal_relevance = true }).task;

    auto axiom_evaluator = planning::AxiomEvaluator<Kind>::create(task);
    auto state_repository = planning::StateRepository<Kind>::create(task);
    auto successor_generator = planning::SuccessorGenerator<Kind>::create(task);

    auto environment = std::make_shared<planning::Environment<tyr::DeterministicTag, Kind>>(successor_generator, state_repository, axiom_evaluator);
    return SearchContext<Kind> { std::move(task),
                                 std::move(state_repository),
                                 std::move(axiom_evaluator),
                                 std::move(successor_generator),
                                 std::move(environment) };
}

template<TaskKind Kind>
void expect_repository_statistics(const SearchContext<Kind>& context, const planning::Statistics& statistics)
{
    const auto& state_repository = *context.state_repository;
    const auto& task_repository = *context.task->repository();

    EXPECT_EQ(statistics.num_registered_states(), state_repository.template size<::tyr::planning::UnextendedState<Kind>>());
    EXPECT_EQ(statistics.state_storage_memory_usage(), state_repository.memory_usage());
    EXPECT_EQ(statistics.action_bindings_memory_usage(), task_repository.template memory_usage<ygg::Row<formalism::ActionVariant<LiftedTag>>>());
    EXPECT_EQ(statistics.predicate_bindings_memory_usage(),
              task_repository.template memory_usage<ygg::Row<formalism::Predicate<formalism::StaticTag>>>()
                  + task_repository.template memory_usage<ygg::Row<formalism::Predicate<formalism::FluentTag>>>()
                  + task_repository.template memory_usage<ygg::Row<formalism::Predicate<formalism::DerivedTag>>>());
    EXPECT_EQ(statistics.axiom_bindings_memory_usage(), task_repository.template memory_usage<ygg::Row<formalism::Axiom<LiftedTag>>>());
    EXPECT_EQ(statistics.function_bindings_memory_usage(),
              task_repository.template memory_usage<ygg::Row<formalism::Function<formalism::StaticTag>>>()
                  + task_repository.template memory_usage<ygg::Row<formalism::Function<formalism::FluentTag>>>()
                  + task_repository.template memory_usage<ygg::Row<formalism::Function<formalism::TotalCostTag>>>());
}

}

#endif
