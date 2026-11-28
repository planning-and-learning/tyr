/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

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
