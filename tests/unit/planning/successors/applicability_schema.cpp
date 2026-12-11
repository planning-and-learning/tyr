// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/successors/applicability_schema.hpp"

#include <gtest/gtest.h>
#include <tyr/planning/successors/applicability.hpp>

namespace tyr::tests
{

TEST(TyrPlanningApplicabilityTest, GroundSchemaQueriesMatchFilteredSuccessors)
{
    expect_schema_queries_match_filtered_successors<GroundTag>();
    expect_schema_queries_match_filtered_successors<GroundTag, true>();
}

TEST(TyrPlanningApplicabilityTest, LiftedSchemaQueriesMatchFilteredSuccessors)
{
    expect_schema_queries_match_filtered_successors<LiftedTag>();
    expect_schema_queries_match_filtered_successors<LiftedTag, true>();
}

TEST(TyrPlanningApplicabilityTest, GroundLiveApplicableActionsAreIndependent) { expect_live_applicable_actions_are_independent<GroundTag>(); }

TEST(TyrPlanningApplicabilityTest, LiftedLiveApplicableActionsAreIndependent) { expect_live_applicable_actions_are_independent<LiftedTag>(); }

}  // namespace tyr::tests
