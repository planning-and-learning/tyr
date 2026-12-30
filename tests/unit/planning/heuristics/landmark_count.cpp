// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/landmark_count.hpp"

#include "heuristic.hpp"
#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "tyr/planning/environments/deterministic/algorithms/astar_eager.hpp"
#include "tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp"
#include "tyr/planning/programs/rpg.hpp"

#include <algorithm>
#include <filesystem>
#include <limits>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace tyr::tests
{
namespace
{

/// The goal's literals, as they are formatted.
std::set<std::string> goal_literals(formalism::ConjunctiveConditionView<GroundTag> goal)
{
    auto result = std::set<std::string> {};
    const auto negation = [](const auto atom) { return fmt::format("(not {})", atom); };
    for (const auto fact : goal.facts(formalism::PositiveTag {}))
        if (const auto atom = fact.atom())
            result.insert(fmt::format("{}", *atom));
        else
            for (const auto other : fact.variable().atoms())
                result.insert(negation(other));
    for (const auto fact : goal.facts(formalism::NegativeTag {}))
        if (const auto atom = fact.atom())
            result.insert(negation(*atom));
    for (const auto literal : goal.literals(formalism::DerivedTag {}))
        result.insert(fmt::format("{}", literal));
    return result;
}

/// The count by its definition, from whether each landmark holds in each state of the path.
ygg::float_t count(const tyr::planning::FactLandmarkGraph& graph, const std::set<std::string>& goal, const std::vector<std::vector<bool>>& holds)
{
    const auto is_reached = [&](auto landmark) { return std::ranges::any_of(holds, [&](const auto& state) { return state[landmark]; }); };
    auto result = ygg::float_t { 0 };
    for (const auto landmark : graph.vertices())
    {
        const auto name = std::visit([](const auto& literal) { return fmt::format("{}", literal); }, graph.vertex_value(landmark));
        const auto is_needed = goal.contains(name) || !std::ranges::all_of(graph.neighbours(landmark), is_reached);
        if (!is_reached(landmark) || (!holds.back()[landmark] && is_needed))
            ++result;
    }
    return result;
}

template<TaskKind Kind>
void expect_count_along_random_paths(const std::filesystem::path& domain_file, const std::filesystem::path& task_file, bool positive_normal_form)
{
    auto context = create_heuristic_context<Kind>(domain_file, task_file);
    const auto program = tyr::planning::RPGProgram<Kind>::create(context.task, tyr::CostMode::UNIT, true, positive_normal_form);
    auto heuristic = tyr::planning::LandmarkCountHeuristic<Kind>::create(context.task, positive_normal_form);
    const auto initial_node = owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto graph = tyr::planning::compute_fact_landmarks<Kind>(program, built_state(initial_node));
    if (!graph)
    {
        EXPECT_EQ(heuristic->evaluate(built_state(initial_node)), std::numeric_limits<ygg::float_t>::infinity());
        return;
    }
    const auto goal = goal_literals(context.task->task().goal());

    // NOLINTNEXTLINE(bugprone-random-generator-seed): a fixed seed keeps the test reproducible
    auto rng = std::mt19937 { 0 };
    for (auto walk = 0; walk < 5; ++walk)
    {
        auto holds = std::vector<std::vector<bool>> {};
        auto visited = std::set<ygg::uint_t> {};
        auto parent = std::optional<tyr::planning::StateView<Kind>> {};
        auto nodes = OwnedNodeBuilderViewList<Kind> {};
        nodes.push_back(initial_node);
        while (!nodes.empty() && holds.size() < 20)
        {
            const auto node = nodes[std::uniform_int_distribution<size_t>(0, nodes.size() - 1)(rng)];
            const auto state = built_state(node);
            // A state keeps its first path.
            if (!visited.insert(state.pack().index().value).second)
                break;
            auto& in_state = holds.emplace_back();
            for (const auto landmark : graph->vertices())
                in_state.push_back(
                    std::visit([&](const auto& literal) { return state.test(literal.atom()) == literal.polarity(); }, graph->vertex_value(landmark)));
            ASSERT_EQ(parent ? heuristic->evaluate_from(*parent, state) : heuristic->evaluate(state), count(*graph, goal, holds))
                << "walk " << walk << ", step " << holds.size() - 1;
            parent = state.pack();
            nodes = get_kept_successor_nodes(*context.successor_generator, node, {}, *context.state_repository, *context.axiom_evaluator);
        }
    }
}

template<TaskKind Kind>
void expect_searches_with_it_solve(const std::filesystem::path& domain_file, const std::filesystem::path& task_file)
{
    const auto context = create_heuristic_context<Kind>(domain_file, task_file);
    auto environment = tyr::planning::Environment<DeterministicTag, Kind>(context.successor_generator, context.state_repository, context.axiom_evaluator);
    auto heuristic = tyr::planning::LandmarkCountHeuristic<Kind>::create(context.task);
    // The second search starts over with the same heuristic.
    for (auto run = 0; run < 2; ++run)
    {
        EXPECT_EQ(tyr::planning::gbfs_lazy::find_solution(environment, *heuristic).status, tyr::planning::SearchStatus::SOLVED);
        EXPECT_EQ(tyr::planning::astar_eager::find_solution(environment, *heuristic).status, tyr::planning::SearchStatus::SOLVED);
    }

    auto parallel = tyr::planning::gbfs_lazy::Options<Kind> {};
    parallel.num_shared_search_workers = 2;
    EXPECT_THROW(tyr::planning::gbfs_lazy::find_solution(environment, *heuristic, parallel), std::invalid_argument);
}

template<TaskKind Kind>
void expect_it_counts_to_the_goal_set()
{
    auto context = create_preferred_action_reset_context<Kind>();
    auto heuristic = tyr::planning::LandmarkCountHeuristic<Kind>::create(context.task);
    const auto initial_node = owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    EXPECT_GT(heuristic->evaluate(built_state(initial_node)), 0);

    const auto successors = get_labeled_successor_nodes(*context.successor_generator, initial_node, {}, *context.state_repository, *context.axiom_evaluator);
    ASSERT_FALSE(successors.empty());
    // It holds initially.
    heuristic->set_goal(ground_condition(context.task, label_binding(successors.front().label())));
    EXPECT_EQ(heuristic->evaluate(built_state(initial_node)), 0);
}

class TyrPlanningLandmarkCountFixture : public testing::TestWithParam<HeuristicCase>
{
};

TEST_P(TyrPlanningLandmarkCountFixture, CountsByDefinitionAlongRandomPaths)
{
    const auto& test_case = GetParam();
    if (test_case.configs.empty())
        GTEST_SKIP() << "a temporal task";
    for (const auto positive_normal_form : { false, true })
        expect_count_along_random_paths<GroundTag>(test_case.domain_file, test_case.task_file, positive_normal_form);
    expect_count_along_random_paths<LiftedTag>(test_case.domain_file, test_case.task_file, false);
}

TEST(TyrPlanningLandmarkCountTest, CountsNegatedAndDerivedLandmarks)
{
    const auto directory = ygg::common::root_path() / "tests/support/data/planning/heuristics/positive_normal_form";
    for (const auto* problem : { "negated_fluent.pddl", "negated_derived.pddl", "derived_goal.pddl", "recursive_axioms.pddl" })
        expect_count_along_random_paths<GroundTag>(directory / "domain.pddl", directory / problem, true);
}

TEST(TyrPlanningLandmarkCountTest, GuidesSequentialSearchesAndRejectsParallelOnes)
{
    const auto directory = std::filesystem::path(BENCHMARKS_DIR) / "classical/tests/gripper";
    expect_searches_with_it_solve<GroundTag>(directory / "domain.pddl", directory / "test-1.pddl");
    expect_searches_with_it_solve<LiftedTag>(directory / "domain.pddl", directory / "test-1.pddl");
}

TEST(TyrPlanningLandmarkCountTest, CountsToTheGoalSet)
{
    expect_it_counts_to_the_goal_set<GroundTag>();
    expect_it_counts_to_the_goal_set<LiftedTag>();
}

INSTANTIATE_TEST_SUITE_P(LMCutCases,
                         TyrPlanningLandmarkCountFixture,
                         testing::ValuesIn(load_cases("tests/support/data/planning/heuristics/ground/lmcut.json")),
                         [](const auto& test) { return test.param.name; });

}
}
