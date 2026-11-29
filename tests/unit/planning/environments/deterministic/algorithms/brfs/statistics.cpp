// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "statistics.hpp"

#include <gtest/gtest.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/algorithms/brfs.hpp>

namespace tyr::tests
{
namespace
{
class GroundBrfsStatisticsTest : public ::testing::TestWithParam<SearchCase>
{
};

TEST_P(GroundBrfsStatisticsTest, StatisticsMatchFixture) { check_brfs_case<GroundTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningGroundBrfsStatistics,
                         GroundBrfsStatisticsTest,
                         ::testing::ValuesIn(load_search_cases("tests/support/data/planning/algorithms/ground/brfs.json")),
                         [](const testing::TestParamInfo<SearchCase>& param_info) { return param_info.param.name; });
}
}

namespace tyr::tests
{
namespace
{
class LiftedBrfsStatisticsTest : public ::testing::TestWithParam<SearchCase>
{
};

TEST_P(LiftedBrfsStatisticsTest, StatisticsMatchFixture) { check_brfs_case<LiftedTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningLiftedBrfsStatistics,
                         LiftedBrfsStatisticsTest,
                         ::testing::ValuesIn(load_search_cases("tests/support/data/planning/algorithms/lifted/brfs.json")),
                         [](const testing::TestParamInfo<SearchCase>& param_info) { return param_info.param.name; });
}
}
