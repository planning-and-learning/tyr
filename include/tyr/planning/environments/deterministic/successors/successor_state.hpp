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

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_STATE_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_STATE_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_delta.hpp"

#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// A deterministic transition's successor as the generator wrote it from a node: its state, a builder of the node's state
/// repository, neither closed under the axioms nor registered (find_successor, extend_successor and register_successor
/// do that, each its own step); its auxiliary value, the cost term the metric reads; and its exact changes to the node's
/// state.
template<TaskKind Kind>
struct SuccessorState
{
    StateBuilderHandle<Kind> state;
    ygg::float_t auxiliary_value = 0;
    StateDelta delta;
};

}

#endif
