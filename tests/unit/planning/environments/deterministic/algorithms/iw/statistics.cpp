// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "statistics.hpp"

#include <gtest/gtest.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw.hpp>

namespace tyr::tests
{
namespace
{
class GroundIwStatisticsTest : public ::testing::TestWithParam<IwCase>
{
};

TEST_P(GroundIwStatisticsTest, MatchesExpectedOutcome) { check_iw_case<GroundTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningGroundIwStatistics,
                         GroundIwStatisticsTest,
                         ::testing::ValuesIn(load_cases("tests/support/data/planning/algorithms/ground/iw.json")),
                         [](const testing::TestParamInfo<IwCase>& param_info) { return param_info.param.name; });
}
}

namespace tyr::tests
{
namespace
{
class LiftedIwStatisticsTest : public ::testing::TestWithParam<IwCase>
{
};

TEST_P(LiftedIwStatisticsTest, MatchesExpectedOutcome) { check_iw_case<LiftedTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningLiftedIwStatistics,
                         LiftedIwStatisticsTest,
                         ::testing::ValuesIn(load_cases("tests/support/data/planning/algorithms/lifted/iw.json")),
                         [](const testing::TestParamInfo<IwCase>& param_info) { return param_info.param.name; });
}
}
