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

/// The plan from `initial` (a packed node of `states`) through a known applicable action sequence, each successor
/// registered.
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind> replay_plan(const urd::data<Node<Kind>>& initial,
                                                std::span<const formalism::ActionRowView> actions,
                                                SuccessorGenerator<Kind>& generator,
                                                StateRepository<Kind>& states,
                                                AxiomEvaluator<Kind>& axioms);

}

#endif
