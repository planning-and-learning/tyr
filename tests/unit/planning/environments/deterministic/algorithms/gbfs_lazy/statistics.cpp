// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "statistics.hpp"

#include <gtest/gtest.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp>

namespace tyr::tests
{
namespace
{
class GroundGbfsStatisticsTest : public ::testing::TestWithParam<SearchCase>
{
};

TEST_P(GroundGbfsStatisticsTest, StatisticsMatchFixture) { check_gbfs_case<GroundTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningGroundGbfsStatistics,
                         GroundGbfsStatisticsTest,
                         ::testing::ValuesIn(load_search_cases("tests/support/data/planning/algorithms/ground/gbfs.json")),
                         [](const testing::TestParamInfo<SearchCase>& param_info) { return param_info.param.name; });
}
}

namespace tyr::tests
{
namespace
{
class LiftedGbfsStatisticsTest : public ::testing::TestWithParam<SearchCase>
{
};

TEST_P(LiftedGbfsStatisticsTest, StatisticsMatchFixture) { check_gbfs_case<LiftedTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningLiftedGbfsStatistics,
                         LiftedGbfsStatisticsTest,
                         ::testing::ValuesIn(load_search_cases("tests/support/data/planning/algorithms/lifted/gbfs.json")),
                         [](const testing::TestParamInfo<SearchCase>& param_info) { return param_info.param.name; });
}
}
