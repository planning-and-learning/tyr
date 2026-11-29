// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLANS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLANS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_builder.hpp"
#include "tyr/planning/nodes/node_data.hpp"

#include <span>
#include <urd/elements/data.hpp>

namespace tyr::planning
{

/// The plan from `initial` (a packed node of the environment's state repository) through a known applicable action
/// sequence (each action applied, or started where it is durative), each step's transition stored and its successor
/// registered. std::invalid_argument where an action cannot happen, violates an open durative action's over-all
/// condition, or the last node does not reach the goal (as a search checks it: ConjunctiveGoalStrategy).
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_plan(Environment<DeterministicTag, Kind>& environment, const urd::data<Node<Kind>>& initial, std::span<const formalism::ActionRowView> actions);

}

#endif
