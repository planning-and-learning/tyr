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

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSORS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSORS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_state.hpp"
#include "tyr/planning/nodes/node_view.hpp"

#include <concepts>
#include <type_traits>
#include <vector>

namespace tyr::planning
{

/// Every step at once in the deterministic environment: the successors of `node` (of `repository`), kept, each a labeled
/// node, its state closed under the axioms. With `intern` (the default) the state is registered and the label's action
/// binding interned (find_successor, extend_successor, register_successor, intern_action_binding); without, nothing is:
/// the state stays a builder and a borrowed binding a row of the label's own (extend_successor, successor_node).
template<std::same_as<DeterministicTag> E, TaskKind Kind>
std::vector<OwnedLabeledNodeBuilderView<Kind>> get_successors(SuccessorGenerator<Kind>& generator,
                                                              StateRepository<Kind>& repository,
                                                              AxiomEvaluator<Kind>& axiom_evaluator,
                                                              const std::type_identity_t<NodeBuilderView<Kind>>& node,
                                                              bool intern = true);

/// The lookup for a deterministic successor state of `node` in `repository` (the node's, or another of its task, whose
/// builder the successor state then is): whether a state of its identity is registered already. If so, the successor
/// state is given that state's index and its derived atoms (find_state), so its axioms are not evaluated again.
template<TaskKind Kind>
bool find_successor(StateRepository<Kind>& repository, const std::type_identity_t<NodeBuilderView<Kind>>& node, SuccessorState<Kind>& successor_state);

/// The axiom step for a deterministic successor state of `node`: closes it under the axioms in place, unless it has its
/// index already (the lookup found it registered: it holds its derived atoms).
template<TaskKind Kind>
void extend_successor(AxiomEvaluator<Kind>& axiom_evaluator, const std::type_identity_t<NodeBuilderView<Kind>>& node, SuccessorState<Kind>& successor_state);

/// Registering for a deterministic successor state of `node`, which holds its axiom closure (the lookup found it, or
/// extend_successor closed it): its node, its state registered in `repository` unless it is already (stored as its
/// changes to the state of `node` where that is registered in the same storage), and its metric. The successor state
/// is consumed: its state becomes the node's. No axiom is evaluated here.
template<TaskKind Kind>
NodeBuilder<Kind>
register_successor(StateRepository<Kind>& repository, const std::type_identity_t<NodeBuilderView<Kind>>& node, SuccessorState<Kind>& successor_state);

/// Without interning: the node of a deterministic successor state of `node`, its state as it is (closed under the
/// axioms by extend_successor, registered nowhere) and its metric. The successor state is consumed.
template<TaskKind Kind>
NodeBuilder<Kind> successor_node(const std::type_identity_t<NodeBuilderView<Kind>>& node, SuccessorState<Kind>& successor_state);

}

#endif
