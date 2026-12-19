// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/rpg_ff.hpp"

#include "heuristic.hpp"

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
{ expect_general_costs_read_static_function_terms<GroundTag, tyr::planning::FFRPGHeuristic>(2); }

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
{ expect_general_costs_read_static_function_terms<LiftedTag, tyr::planning::FFRPGHeuristic>(2); }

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
