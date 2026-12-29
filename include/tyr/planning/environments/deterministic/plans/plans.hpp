// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLANS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLANS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_builder.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <span>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>

namespace tyr::planning
{

/// The plan from `initial` (a node of the environment's state repository) through a known applicable action
/// sequence (each action applied, or started where it is durative), each step's transition its successor's own label and
/// its successor registered. std::invalid_argument where an action cannot happen, violates an open durative action's over-all
/// condition, or the last node does not reach the goal (as a search checks it: ConjunctiveGoalStrategy). A temporal plan
/// gets its schedule (schedule_plan), which validates it.
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind> replay_plan(Environment<DeterministicTag, Kind>& environment,
                                                const UnextendedNodeBuilderView<Kind>& initial,
                                                std::span<const formalism::ActionRowView> actions);

/// The plan from `initial` through known transitions (applications, starts, ends and timed initial literals), each stored and its successor registered,
/// validated and scheduled as replay_plan over actions.
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind> replay_transitions(Environment<DeterministicTag, Kind>& environment,
                                                       const UnextendedNodeBuilderView<Kind>& initial,
                                                       std::span<const TransitionLabel<Kind>> transitions);

/// Likewise, through successors' labels (each stored in the environment's state repository: std::invalid_argument for
/// a label of a successor's own, not stored yet).
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind> replay_transitions(Environment<DeterministicTag, Kind>& environment,
                                                       const UnextendedNodeBuilderView<Kind>& initial,
                                                       std::span<const TransitionVariantChildView<Kind>> transitions);

/// Gives a temporal plan its schedule (plan.times, plan.durations): its labels stepped through again from its start node
/// in `environment` (whose state repository holds it), each happening's temporal network recorded into one over all of
/// them, and its earliest times (each checked against every bound recorded); the plan's metric is its value at the
/// schedule (its total-time the makespan). std::invalid_argument where a step cannot happen again, the goal does not
/// hold, or no schedule exists. Nothing for a task without durative actions.
template<TaskKind Kind>
void schedule_plan(Environment<DeterministicTag, Kind>& environment, PlanBuilder<DeterministicTag, Kind>& plan);
}

#endif
