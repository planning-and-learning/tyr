// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_TESTS_PLANNING_HEURISTICS_HEURISTIC_HPP_
#define TYR_TESTS_PLANNING_HEURISTICS_HEURISTIC_HPP_

#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "planning/parser.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/heuristics/rpg_add.hpp"
#include "tyr/planning/heuristics/rpg_ff.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <boost/json.hpp>
#include <filesystem>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>
#include <yggdrasil/serialization/json.hpp>
#include <yggdrasil/serialization/json_suite.hpp>

namespace tyr::tests
{

struct HeuristicExpectation
{
    CostMode cost_mode;
    bool positive_normal_form;
    std::optional<ygg::float_t> h;
};

struct HeuristicCase
{
    std::string name;
    std::filesystem::path domain_file;
    std::filesystem::path task_file;
    urd::Sequence<std::pair<std::string, HeuristicExpectation>> configs;
};

inline void PrintTo(const HeuristicCase& test_case, std::ostream* os) { *os << test_case.name << " (" << test_case.task_file << ")"; }

inline std::optional<ygg::float_t> parse_optional_float(const boost::json::object& object, const char* key)
{
    const auto* value = object.if_contains(key);
    if (!value)
        return std::nullopt;
    return boost::json::value_to<ygg::float_t>(*value);
}

inline CostMode parse_cost_mode(const std::string& key)
{
    if (key == "unit")
        return CostMode::UNIT;
    if (key == "general")
        return CostMode::GENERAL;
    throw std::runtime_error("parse_cost_mode(...): unknown cost mode: " + key);
}

inline HeuristicExpectation parse_expectation(const std::string& key, const boost::json::object& object)
{
    // The key: the cost mode, and whether the relaxation keeps negated and derived conditions.
    constexpr auto suffix = std::string_view("_positive_normal_form");
    const auto positive_normal_form = key.ends_with(suffix);
    const auto cost_mode = positive_normal_form ? key.substr(0, key.size() - suffix.size()) : key;
    return HeuristicExpectation { parse_cost_mode(cost_mode), positive_normal_form, parse_optional_float(object, "h") };
}

inline HeuristicCase parse_case(const boost::json::object& object)
{
    auto result = HeuristicCase { ygg::common::as_string(object, "name", "case"),
                                  ygg::common::resolve_path(std::filesystem::path(BENCHMARKS_DIR), ygg::common::as_string(object, "domain_file", "case")),
                                  ygg::common::resolve_path(std::filesystem::path(BENCHMARKS_DIR), ygg::common::as_string(object, "task_file", "case")),
                                  {} };
    if (const auto* configs_value = object.if_contains("configs"))
        for (const auto& [key, value] : configs_value->as_object())
            result.configs.emplace_back(std::string(key), parse_expectation(std::string(key), value.as_object()));
    return result;
}

inline urd::Sequence<HeuristicCase> load_cases(const std::filesystem::path& fixture)
{
    const auto suite = ygg::common::load_json_file(ygg::common::root_path() / fixture);
    const auto& suite_object = ygg::common::as_object(suite, "suite");
    auto result = urd::Sequence<HeuristicCase> {};
    for (const auto& case_value : ygg::common::as_array(suite_object, "cases", "suite"))
        result.push_back(parse_case(ygg::common::as_object(case_value, "case")));
    return result;
}

template<TaskKind Kind>
struct HeuristicContext
{
    tyr::planning::TaskPtr<Kind> task;
    tyr::planning::StateRepositoryPtr<Kind> state_repository;
    tyr::planning::AxiomEvaluatorPtr<Kind> axiom_evaluator;
    tyr::planning::SuccessorGeneratorPtr<Kind> successor_generator;
};

template<TaskKind Kind>
HeuristicContext<Kind> create_heuristic_context(const tyr::planning::TaskPtr<LiftedTag>& lifted_task)
{
    auto task = tyr::planning::TaskPtr<Kind> {};
    if constexpr (std::is_same_v<Kind, LiftedTag>)
        task = std::move(lifted_task);
    else
        task = lifted_task->instantiate_ground_task({ .disable_goal_relevance = true }).task;

    auto axiom_evaluator = tyr::planning::AxiomEvaluator<Kind>::create(task);
    auto state_repository = tyr::planning::StateRepository<Kind>::create(task);
    auto successor_generator = tyr::planning::SuccessorGenerator<Kind>::create(task);

    return HeuristicContext<Kind> { std::move(task), std::move(state_repository), std::move(axiom_evaluator), std::move(successor_generator) };
}

template<TaskKind Kind>
HeuristicContext<Kind> create_heuristic_context(const std::filesystem::path& domain_file, const std::filesystem::path& task_file)
{ return create_heuristic_context<Kind>(tyr::planning::Task<LiftedTag>::create(make_test_parser(domain_file).parse_task(task_file))); }

inline bool should_check(const HeuristicExpectation& expectation) { return expectation.h.has_value(); }

template<TaskKind Kind>
HeuristicContext<Kind> create_preferred_action_reset_context()
{
    const auto fixture_dir = ygg::common::root_path() / "tests/support/data/planning/heuristics/preferred_action_reset";
    return create_heuristic_context<Kind>(fixture_dir / "domain.pddl", fixture_dir / "problem.pddl");
}

template<TaskKind Kind>
void expect_relaxed_plan_reset_after_dead_end()
{
    auto context = create_preferred_action_reset_context<Kind>();
    auto heuristic = tyr::planning::FFRPGHeuristic<Kind>::create(context.task);
    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);

    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 1);
    EXPECT_FALSE(heuristic->relaxed_plan()->empty());

    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*context.successor_generator, initial_node, {}, *context.state_repository, *context.axiom_evaluator);
    const auto dead_end =
        std::ranges::find_if(successors,
                             [](const auto& successor) { return tyr::tests::label_binding(successor.label()).relation().name().str() == "consume"; });
    ASSERT_NE(dead_end, successors.end());
    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(dead_end->node())), std::numeric_limits<ygg::float_t>::infinity());
    EXPECT_TRUE(heuristic->relaxed_plan()->empty());
}

template<TaskKind Kind>
void expect_builtin_set_goal_reconfigures_evaluator()
{
    auto context = create_preferred_action_reset_context<Kind>();
    auto heuristic = tyr::planning::AddRPGHeuristic<Kind>::create(context.task);
    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);

    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 1);

    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*context.successor_generator, initial_node, {}, *context.state_repository, *context.axiom_evaluator);
    const auto achieve =
        std::ranges::find_if(successors,
                             [](const auto& successor) { return tyr::tests::label_binding(successor.label()).relation().name().str() == "achieve"; });
    ASSERT_NE(achieve, successors.end());
    heuristic->set_goal(tyr::tests::ground_condition(context.task, tyr::tests::label_binding(achieve->label())));

    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 0);
}

template<TaskKind Kind, template<TaskKind K, typename = tyr::planning::StateBuilderView<K>> class Heuristic>
void expect_worker_snapshots_configured_goal()
{
    auto context = create_preferred_action_reset_context<Kind>();
    auto heuristic = Heuristic<Kind>::create(context.task);
    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*context.successor_generator, initial_node, {}, *context.state_repository, *context.axiom_evaluator);
    const auto achieve =
        std::ranges::find_if(successors,
                             [](const auto& successor) { return tyr::tests::label_binding(successor.label()).relation().name().str() == "achieve"; });
    ASSERT_NE(achieve, successors.end());

    heuristic->set_goal(tyr::tests::ground_condition(context.task, tyr::tests::label_binding(achieve->label())));
    auto worker = heuristic->make_worker();

    ASSERT_NE(worker.get(), heuristic.get());
    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 0);
    EXPECT_EQ(worker->evaluate(tyr::tests::built_state(initial_node)), 0);
}

template<TaskKind Kind>
void expect_worker_has_independent_relaxed_plan()
{
    auto context = create_preferred_action_reset_context<Kind>();
    auto heuristic = tyr::planning::FFRPGHeuristic<Kind>::create(context.task);
    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);

    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 1);
    ASSERT_FALSE(heuristic->relaxed_plan()->empty());

    auto worker = heuristic->make_worker();
    EXPECT_TRUE(worker->relaxed_plan()->empty());

    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*context.successor_generator, initial_node, {}, *context.state_repository, *context.axiom_evaluator);
    const auto dead_end =
        std::ranges::find_if(successors,
                             [](const auto& successor) { return tyr::tests::label_binding(successor.label()).relation().name().str() == "consume"; });
    ASSERT_NE(dead_end, successors.end());
    EXPECT_EQ(worker->evaluate(tyr::tests::built_state(dead_end->node())), std::numeric_limits<ygg::float_t>::infinity());
    EXPECT_TRUE(worker->relaxed_plan()->empty());
    EXPECT_FALSE(heuristic->relaxed_plan()->empty());
}

/// With GENERAL costs an action costs its static function term in its binding: driving over b (2 + 3) beats flying (the
/// nullary fee, 10); FF counts the two drives it then chooses. GENERAL_PLUS_ONE adds 1 per drive.
template<TaskKind Kind, template<TaskKind K, typename = tyr::planning::StateBuilderView<K>> class Heuristic>
void expect_general_costs_read_static_function_terms(ygg::float_t expected, ygg::float_t expected_plus_one)
{
    const auto fixture = ygg::common::root_path() / "tests/support/data/planning/heuristics/static_function_costs";
    auto context = create_heuristic_context<Kind>(fixture / "domain.pddl", fixture / "problem.pddl");
    const auto state_node = owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto state = built_state(state_node);
    EXPECT_EQ(Heuristic<Kind>::create(context.task, CostMode::GENERAL)->evaluate(state), expected);
    EXPECT_EQ(Heuristic<Kind>::create(context.task, CostMode::GENERAL_PLUS_ONE)->evaluate(state), expected_plus_one);
}

inline void expect_optional_eq(ygg::float_t actual, std::optional<ygg::float_t> expected)
{
    if (expected)
    {
        EXPECT_DOUBLE_EQ(static_cast<double>(actual), static_cast<double>(*expected));
    }
}

/// Evaluating alternating states replaces the previous relaxed model each time.
template<TaskKind Kind, template<TaskKind K, typename = tyr::planning::StateBuilderView<K>> class Heuristic>
void expect_alternating_states_replace_previous_model()
{
    auto context = create_preferred_action_reset_context<Kind>();
    auto heuristic = Heuristic<Kind>::create(context.task);
    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*context.successor_generator, initial_node, {}, *context.state_repository, *context.axiom_evaluator);
    const auto dead_end =
        std::ranges::find_if(successors,
                             [](const auto& successor) { return tyr::tests::label_binding(successor.label()).relation().name().str() == "consume"; });
    const auto goal =
        std::ranges::find_if(successors,
                             [](const auto& successor) { return tyr::tests::label_binding(successor.label()).relation().name().str() == "achieve"; });
    ASSERT_NE(dead_end, successors.end());
    ASSERT_NE(goal, successors.end());

    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 1);
    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(dead_end->node())), std::numeric_limits<ygg::float_t>::infinity());
    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 1);
    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(goal->node())), 0);
    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 1);
    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 1);
}

/// The heuristic of a configuration: LM-cut takes no rule splitting, the others split by default.
template<typename Heuristic>
auto create_heuristic(const auto& task, const HeuristicExpectation& configuration)
{
    if constexpr (requires { Heuristic::create(task, CostMode::UNIT, true, true); })
        return Heuristic::create(task, configuration.cost_mode, true, configuration.positive_normal_form);
    else
        return Heuristic::create(task, configuration.cost_mode, configuration.positive_normal_form);
}

/// The heuristic value of the initial state matches the fixture for each configuration.
template<TaskKind Kind, template<TaskKind K, typename = tyr::planning::StateBuilderView<K>> class Heuristic>
void check_heuristic_case(const HeuristicCase& test_case)
{
    auto context = create_heuristic_context<Kind>(test_case.domain_file, test_case.task_file);
    const auto initial_state_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto initial_state = tyr::tests::built_state(initial_state_node);

    for (const auto& [key, expectation] : test_case.configs)
    {
        if (!should_check(expectation))
            continue;

        SCOPED_TRACE(key);
        auto heuristic = create_heuristic<Heuristic<Kind>>(context.task, expectation);
        const auto value = heuristic->evaluate(initial_state);

        ASSERT_NE(value, std::numeric_limits<ygg::float_t>::infinity());
        expect_optional_eq(value, expectation.h);
    }
}

}

#endif
