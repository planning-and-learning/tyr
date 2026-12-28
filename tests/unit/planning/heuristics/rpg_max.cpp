// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/rpg_max.hpp"

#include "heuristic.hpp"

namespace tyr::tests
{
namespace
{
class GroundHeuristicFixtureTest : public ::testing::TestWithParam<HeuristicCase>
{
};

TEST(TyrPlanningGroundMaxRPGHeuristicTest, GeneralCostsReadStaticFunctionTerms)
{ expect_general_costs_read_static_function_terms<GroundTag, tyr::planning::MaxRPGHeuristic>(5, 7); }

TEST(TyrPlanningGroundHeuristicWorkerTest, SnapshotsConfiguredGoal) { expect_worker_snapshots_configured_goal<GroundTag, tyr::planning::MaxRPGHeuristic>(); }

TEST(TyrPlanningGroundHeuristicEvaluationTest, AlternatingStatesReplacePreviousModel)
{ expect_alternating_states_replace_previous_model<GroundTag, tyr::planning::MaxRPGHeuristic>(); }

TEST_P(GroundHeuristicFixtureTest, InitialStateMatchesFixture) { check_heuristic_case<GroundTag, tyr::planning::MaxRPGHeuristic>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningGroundHeuristicFixture,
                         GroundHeuristicFixtureTest,
                         ::testing::ValuesIn(load_cases("tests/support/data/planning/heuristics/ground/rpg_max.json")),
                         [](const testing::TestParamInfo<HeuristicCase>& param_info) { return param_info.param.name; });
}
}

namespace tyr::tests
{
namespace
{
class LiftedHeuristicFixtureTest : public ::testing::TestWithParam<HeuristicCase>
{
};

TEST(TyrPlanningLiftedMaxRPGHeuristicTest, GeneralCostsReadStaticFunctionTerms)
{ expect_general_costs_read_static_function_terms<LiftedTag, tyr::planning::MaxRPGHeuristic>(5, 7); }

TEST(TyrPlanningLiftedHeuristicWorkerTest, SnapshotsConfiguredGoal) { expect_worker_snapshots_configured_goal<LiftedTag, tyr::planning::MaxRPGHeuristic>(); }

TEST(TyrPlanningLiftedHeuristicEvaluationTest, AlternatingStatesReplacePreviousModel)
{ expect_alternating_states_replace_previous_model<LiftedTag, tyr::planning::MaxRPGHeuristic>(); }

TEST_P(LiftedHeuristicFixtureTest, InitialStateMatchesFixture) { check_heuristic_case<LiftedTag, tyr::planning::MaxRPGHeuristic>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningLiftedHeuristicFixture,
                         LiftedHeuristicFixtureTest,
                         ::testing::ValuesIn(load_cases("tests/support/data/planning/heuristics/lifted/rpg_max.json")),
                         [](const testing::TestParamInfo<HeuristicCase>& param_info) { return param_info.param.name; });
}
}
