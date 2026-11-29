// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "statistics.hpp"

#include <gtest/gtest.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw.hpp>

namespace tyr::tests
{
namespace
{
class GroundSiwStatisticsTest : public ::testing::TestWithParam<SiwCase>
{
};

TEST_P(GroundSiwStatisticsTest, MatchesExpectedOutcome) { check_siw_case<GroundTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningGroundSiwStatistics,
                         GroundSiwStatisticsTest,
                         ::testing::ValuesIn(load_cases("tests/support/data/planning/algorithms/ground/siw.json")),
                         [](const testing::TestParamInfo<SiwCase>& param_info) { return param_info.param.name; });
}
}

namespace tyr::tests
{
namespace
{
class LiftedSiwStatisticsTest : public ::testing::TestWithParam<SiwCase>
{
};

TEST_P(LiftedSiwStatisticsTest, MatchesExpectedOutcome) { check_siw_case<LiftedTag>(GetParam()); }

INSTANTIATE_TEST_SUITE_P(TyrPlanningLiftedSiwStatistics,
                         LiftedSiwStatisticsTest,
                         ::testing::ValuesIn(load_cases("tests/support/data/planning/algorithms/lifted/siw.json")),
                         [](const testing::TestParamInfo<SiwCase>& param_info) { return param_info.param.name; });
}
}
