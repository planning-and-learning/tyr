// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLANS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLANS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_builder.hpp"
#include "tyr/planning/nodes/node_data.hpp"
#include "tyr/planning/successors/transition_label.hpp"

#include <span>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>

namespace tyr::planning
{

/// The plan from `initial` (a packed node of the environment's state repository) through a known applicable action
/// sequence (each action applied, or started where it is durative), each step's transition stored and its successor
/// registered. std::invalid_argument where an action cannot happen, violates an open durative action's over-all
/// condition, or the last node does not reach the goal (as a search checks it: ConjunctiveGoalStrategy). A temporal plan
/// gets its schedule (schedule_plan), which validates it.
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_plan(Environment<DeterministicTag, Kind>& environment, const urd::data<Node<Kind>>& initial, std::span<const formalism::ActionRowView> actions);

/// The plan from `initial` through known transitions (applications, starts, ends and timed initial literals, each with
/// its case: TransitionLabel::branch), each stored and its successor registered, validated and scheduled as replay_plan
/// over actions.
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_transitions(Environment<DeterministicTag, Kind>& environment, const urd::data<Node<Kind>>& initial, std::span<const TransitionLabel<Kind>> transitions);

/// Likewise, through transitions stored in the environment's state repository (labeled nodes' labels).
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_transitions(Environment<DeterministicTag, Kind>& environment, const urd::data<Node<Kind>>& initial, std::span<const urd::index<Transition>> transitions);

/// Gives a temporal plan its schedule (plan.times, plan.durations): its labels replayed from its start node in
/// `environment` (whose state repository holds it), what each happening requires recorded (its network's bounds, its
/// durations' bounds, its constraints over durations), the goal's constraints over durations in the last state with
/// them, and one schedule meeting all (the network's earliest times, or the solver's model where constraints over
/// durations are left); each time checked against every bound recorded. Where the metric of the node it ends in depends
/// on durations not fixed yet, the schedule minimizes it (direction-normalized; plan.schedule_optimal where the solver
/// proved that: linear), and the plan's metric and total-cost are their values at it. std::invalid_argument where a step
/// cannot happen again, the goal does not hold, or no schedule exists. Nothing for a task without durative actions.
template<TaskKind Kind>
void schedule_plan(Environment<DeterministicTag, Kind>& environment, PlanBuilder<DeterministicTag, Kind>& plan);
}

#endif
