// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/policies/cost.hpp"

#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/declarations.hpp"

namespace tyr::datalog
{

static_assert(RuleCostPolicyConcept<RuleCostPolicy, GroundTag>);
static_assert(RuleCostPolicyConcept<RuleCostPolicy, LiftedTag>);
static_assert(RuleCostPolicyConcept<RuleCostOverridePolicy<GroundTag>, GroundTag>);
static_assert(RuleCostPolicyConcept<RuleCostOverridePolicy<LiftedTag>, LiftedTag>);

template class RuleCostOverridePolicy<GroundTag>;
template class RuleCostOverridePolicy<LiftedTag>;

}
