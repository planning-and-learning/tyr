// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "statistics.hpp"

#include <gtest/gtest.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager.hpp>

namespace tyr::tests
{
namespace
{
class GroundAstarStatisticsTest : public ::testing::TestWithParam<SearchCase>
{
};

TEST_P(GroundAstarStatisticsTest, StatisticsMatchFixture) { check_astar_case<GroundTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningGroundAstarStatistics,
                         GroundAstarStatisticsTest,
                         ::testing::ValuesIn(load_search_cases("tests/support/data/planning/algorithms/ground/astar.json")),
                         [](const testing::TestParamInfo<SearchCase>& param_info) { return param_info.param.name; });

INSTANTIATE_TEST_SUITE_P(TyrPlanningGroundWeightedAstarStatistics,
                         GroundAstarStatisticsTest,
                         ::testing::ValuesIn(load_search_cases("tests/support/data/planning/algorithms/ground/wastar.json")),
                         [](const testing::TestParamInfo<SearchCase>& param_info) { return param_info.param.name; });
}
}

namespace tyr::tests
{
namespace
{
class LiftedAstarStatisticsTest : public ::testing::TestWithParam<SearchCase>
{
};

TEST_P(LiftedAstarStatisticsTest, StatisticsMatchFixture) { check_astar_case<LiftedTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningLiftedAstarStatistics,
                         LiftedAstarStatisticsTest,
                         ::testing::ValuesIn(load_search_cases("tests/support/data/planning/algorithms/lifted/astar.json")),
                         [](const testing::TestParamInfo<SearchCase>& param_info) { return param_info.param.name; });

INSTANTIATE_TEST_SUITE_P(TyrPlanningLiftedWeightedAstarStatistics,
                         LiftedAstarStatisticsTest,
                         ::testing::ValuesIn(load_search_cases("tests/support/data/planning/algorithms/lifted/wastar.json")),
                         [](const testing::TestParamInfo<SearchCase>& param_info) { return param_info.param.name; });
}
}
