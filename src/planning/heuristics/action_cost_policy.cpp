// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/action_cost_policy.hpp"

#include "../../datalog/ground/solver_impl.hpp"
#include "../../datalog/lifted/solver_impl.hpp"
#include "../../datalog/lifted/workspaces/program_impl.hpp"
#include "tyr/datalog/ground/contexts/program.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination.hpp"

namespace tyr::planning
{

static_assert(datalog::RuleCostPolicyConcept<ActionCostPolicy<GroundTag>, GroundTag>);
static_assert(datalog::RuleCostPolicyConcept<ActionCostPolicy<LiftedTag>, LiftedTag>);

template class ActionCostPolicy<GroundTag>;
template class ActionCostPolicy<LiftedTag>;

}

/// The engines under the policy, as AchieverEvaluator runs them.
namespace tyr::datalog
{

template struct ProgramWorkspace<LiftedTag,
                                 MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>,
                                 NoTerminationPolicy,
                                 planning::ActionCostPolicy<LiftedTag>>;

template void compute_model(ProgramExecutionContext<GroundTag,
                                                    MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>,
                                                    NoTerminationPolicy,
                                                    planning::ActionCostPolicy<GroundTag>>& ctx);
template void compute_model(ProgramExecutionContext<LiftedTag,
                                                    MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>,
                                                    NoTerminationPolicy,
                                                    planning::ActionCostPolicy<LiftedTag>>& ctx);

}
