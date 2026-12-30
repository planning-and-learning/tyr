// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/rpg_ff.hpp"

#include "heuristic.hpp"
#include "tyr/planning/heuristics/landmark_count.hpp"
#include "tyr/planning/heuristics/lmcut.hpp"
#include "tyr/planning/heuristics/rpg_max.hpp"
#include "tyr/planning/programs/rpg.hpp"

#include <fmt/format.h>
#include <set>
#include <stdexcept>
#include <utility>

namespace tyr::tests
{
TEST(TyrPlanningGroundFFRPGHeuristicTest, RelaxedPlanDescribesLatestEvaluation) { expect_relaxed_plan_reset_after_dead_end<GroundTag>(); }

TEST(TyrPlanningGroundFFRPGHeuristicTest, WorkerRelaxedPlanIsIndependent) { expect_worker_has_independent_relaxed_plan<GroundTag>(); }
}

namespace tyr::tests
{
namespace
{
class GroundHeuristicFixtureTest : public ::testing::TestWithParam<HeuristicCase>
{
};

TEST(TyrPlanningGroundFFRPGHeuristicTest, GeneralCostsReadStaticFunctionTerms)
{ expect_general_costs_read_static_function_terms<GroundTag, tyr::planning::FFRPGHeuristic>(5, 7); }

TEST(TyrPlanningGroundHeuristicWorkerTest, SnapshotsConfiguredGoal) { expect_worker_snapshots_configured_goal<GroundTag, tyr::planning::FFRPGHeuristic>(); }

TEST(TyrPlanningGroundHeuristicEvaluationTest, AlternatingStatesReplacePreviousModel)
{ expect_alternating_states_replace_previous_model<GroundTag, tyr::planning::FFRPGHeuristic>(); }

TEST_P(GroundHeuristicFixtureTest, InitialStateMatchesFixture) { check_heuristic_case<GroundTag, tyr::planning::FFRPGHeuristic>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningGroundHeuristicFixture,
                         GroundHeuristicFixtureTest,
                         ::testing::ValuesIn(load_cases("tests/support/data/planning/heuristics/ground/rpg_ff.json")),
                         [](const testing::TestParamInfo<HeuristicCase>& param_info) { return param_info.param.name; });
}
}

namespace tyr::tests
{
TEST(TyrPlanningLiftedFFRPGHeuristicTest, RelaxedPlanDescribesLatestEvaluation) { expect_relaxed_plan_reset_after_dead_end<LiftedTag>(); }

TEST(TyrPlanningLiftedFFRPGHeuristicTest, WorkerRelaxedPlanIsIndependent) { expect_worker_has_independent_relaxed_plan<LiftedTag>(); }
}

namespace tyr::tests
{
namespace
{
class LiftedHeuristicFixtureTest : public ::testing::TestWithParam<HeuristicCase>
{
};

TEST(TyrPlanningLiftedFFRPGHeuristicTest, GeneralCostsReadStaticFunctionTerms)
{ expect_general_costs_read_static_function_terms<LiftedTag, tyr::planning::FFRPGHeuristic>(5, 7); }

TEST(TyrPlanningLiftedHeuristicWorkerTest, SnapshotsConfiguredGoal) { expect_worker_snapshots_configured_goal<LiftedTag, tyr::planning::FFRPGHeuristic>(); }

TEST(TyrPlanningLiftedHeuristicEvaluationTest, AlternatingStatesReplacePreviousModel)
{ expect_alternating_states_replace_previous_model<LiftedTag, tyr::planning::FFRPGHeuristic>(); }

TEST_P(LiftedHeuristicFixtureTest, InitialStateMatchesFixture) { check_heuristic_case<LiftedTag, tyr::planning::FFRPGHeuristic>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningLiftedHeuristicFixture,
                         LiftedHeuristicFixtureTest,
                         ::testing::ValuesIn(load_cases("tests/support/data/planning/heuristics/lifted/rpg_ff.json")),
                         [](const testing::TestParamInfo<HeuristicCase>& param_info) { return param_info.param.name; });
}
}

namespace tyr::tests
{
namespace
{
/// The largest number of variables of a rule of the relaxed task's program.
size_t max_rule_arity(tyr::planning::TaskPtr<LiftedTag> task, bool split_rules)
{
    const auto program = tyr::planning::RPGProgram<LiftedTag>(std::move(task), CostMode::UNIT, split_rules);
    auto result = size_t { 0 };
    for (const auto rule : program.datalog_program().program().rules())
        result = std::max(result, static_cast<size_t>(rule.body().variables().size()));
    return result;
}
}

/// Effects that use different variables get rules of their own, which leaves every cost as it is and still recovers whole actions.
TEST(TyrPlanningLiftedFFRPGHeuristicTest, SplitsEffectsWithDifferentVariables)
{
    auto context = create_heuristic_context<LiftedTag>(task_fixture("rule-splitting/domain.pddl"), task_fixture("rule-splitting/problem.pddl"));
    EXPECT_EQ(max_rule_arity(context.task, false), 3);
    EXPECT_EQ(max_rule_arity(context.task, true), 2);

    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto expect_same_costs = [&](const auto& node)
    {
        const auto state = tyr::tests::built_state(node);
        EXPECT_EQ(tyr::planning::AddRPGHeuristic<LiftedTag>::create(context.task, CostMode::UNIT, true)->evaluate(state),
                  tyr::planning::AddRPGHeuristic<LiftedTag>::create(context.task, CostMode::UNIT, false)->evaluate(state));
        EXPECT_EQ(tyr::planning::MaxRPGHeuristic<LiftedTag>::create(context.task, CostMode::UNIT, true)->evaluate(state),
                  tyr::planning::MaxRPGHeuristic<LiftedTag>::create(context.task, CostMode::UNIT, false)->evaluate(state));
    };
    expect_same_costs(initial_node);
    for (const auto& successor :
         tyr::tests::get_labeled_successor_nodes(*context.successor_generator, initial_node, {}, *context.state_repository, *context.axiom_evaluator))
        expect_same_costs(successor.node());

    // clear(b3) takes b2 away, and clear(b2) takes b1 away: to which block does not matter to either.
    auto heuristic = tyr::planning::FFRPGHeuristic<LiftedTag>::create(context.task);
    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 3);
    auto plan = std::set<std::string> {};
    for (const auto action : *heuristic->relaxed_plan())
        plan.insert(fmt::format("{}", action));
    ASSERT_EQ(plan.size(), 3);
    EXPECT_TRUE(plan.contains("(move b3 base b1)"));
    EXPECT_TRUE(std::ranges::any_of(plan, [](const auto& action) { return action.starts_with("(move b1 b2 "); }));
    EXPECT_TRUE(std::ranges::any_of(plan, [](const auto& action) { return action.starts_with("(move b2 b3 "); }));
}

/// Equal projections of different actions are one rule, and each use of it recovers the action's own parameters.
TEST(TyrPlanningLiftedFFRPGHeuristicTest, SharesProjectionsBetweenActions)
{
    auto context = create_heuristic_context<LiftedTag>(task_fixture("shared-projections/domain.pddl"), task_fixture("shared-projections/problem.pddl"));
    const auto program = tyr::planning::RPGProgram<LiftedTag>(context.task, CostMode::UNIT, true);
    // The projection, the rule of first and second, and the rule of third.
    EXPECT_EQ(program.datalog_program().program().rules().size(), 3);

    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    auto heuristic = tyr::planning::FFRPGHeuristic<LiftedTag>::create(context.task);
    EXPECT_EQ(heuristic->evaluate(tyr::tests::built_state(initial_node)), 2);
    const auto achieves = [](const std::string& action, const std::string& name, const std::string& p, bool p_first)
    {
        return std::ranges::any_of(std::array { "c", "d", "e" },
                                   [&](const std::string& q) { return action == fmt::format("({} {} {})", name, p_first ? p : q, p_first ? q : p); });
    };
    for (const auto binding : *heuristic->relaxed_plan())
    {
        const auto action = fmt::format("{}", binding);
        EXPECT_TRUE(achieves(action, "first", "a", true) || achieves(action, "second", "a", false) || achieves(action, "third", "b", true)) << action;
    }
}
}

namespace tyr::tests
{
namespace
{
/// Heuristics that share a program, evaluated in turns, have the values of those with their own.
template<TaskKind Kind>
void expect_shared_program_keeps_values()
{
    auto context = create_heuristic_context<Kind>(task_fixture("shared-projections/domain.pddl"), task_fixture("shared-projections/problem.pddl"));
    const auto node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto state = tyr::tests::built_state(node);

    const auto program = tyr::planning::RPGProgram<Kind>::create(context.task);
    const auto expect_equal = [&](auto& shared, auto& own)
    {
        EXPECT_EQ(shared.task(), context.task.get());
        EXPECT_EQ(shared.evaluate(state), own.evaluate(state));
    };
    const auto ff = tyr::planning::FFRPGHeuristic<Kind>::create(program);
    expect_equal(*ff, *tyr::planning::FFRPGHeuristic<Kind>::create(context.task));
    expect_equal(*tyr::planning::LandmarkCountHeuristic<Kind>::create(program), *tyr::planning::LandmarkCountHeuristic<Kind>::create(context.task));
    expect_equal(*tyr::planning::MaxRPGHeuristic<Kind>::create(program), *tyr::planning::MaxRPGHeuristic<Kind>::create(context.task));
    EXPECT_EQ(ff->evaluate(state), tyr::planning::FFRPGHeuristic<Kind>::create(context.task)->evaluate(state));
}
}

TEST(TyrPlanningGroundRPGProgramTest, SharedProgramKeepsValues) { expect_shared_program_keeps_values<GroundTag>(); }

TEST(TyrPlanningLiftedRPGProgramTest, SharedProgramKeepsValues) { expect_shared_program_keeps_values<LiftedTag>(); }

TEST(TyrPlanningLiftedRPGProgramTest, LMCutRejectsSplitRules)
{
    auto context = create_heuristic_context<LiftedTag>(task_fixture("shared-projections/domain.pddl"), task_fixture("shared-projections/problem.pddl"));
    using Program = tyr::planning::RPGProgram<LiftedTag>;
    using LMCut = tyr::planning::LMCutHeuristic<LiftedTag>;
    EXPECT_THROW(LMCut::create(Program::create(context.task)), std::invalid_argument);
    EXPECT_NO_THROW(LMCut::create(Program::create(context.task, CostMode::UNIT, false)));
}
}
