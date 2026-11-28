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

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_LABEL_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_LABEL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"

#include <cstdint>
#include <optional>

namespace tyr::planning
{

/// A transition a node offers, borrowed (valid during the callback that receives it): its kind, the action binding it
/// applies or starts (none for an end and for timed initial literals) and, for an end, the position of the open action
/// among its state's.
template<TaskKind Kind>
struct TransitionLabel
{
    TransitionKind kind = TransitionKind::APPLY;
    std::optional<ActionBindingView<Kind>> binding;
    std::uint32_t open = 0;
};

/// `binding` interned into the task's repository, after validating its schema, objects and arity (invalid_argument
/// otherwise): a label a caller keeps (a ground binding is its ground action's row, interned already).
template<TaskKind Kind>
formalism::ActionRowView intern_action_binding(SuccessorGenerator<Kind>& generator, formalism::Builder& builder, ActionBindingView<Kind> binding);

}

#endif
