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

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSORS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSORS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_state.hpp"
#include "tyr/planning/environments/general/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successor_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_label.hpp"

#include <concepts>
#include <cstddef>
#include <functional>
#include <span>
#include <type_traits>
#include <vector>

// The successors of a node, in steps that stay apart. A successor generator, one per task and kind, generates: it writes a
// transition's successor, its states neither closed under the axioms nor registered, and interns nothing. With
// interning, three steps follow, each its own function: the lookup (find_outcomes) gives a state that is registered
// already its index and its derived atoms; the axiom step (extend_outcomes), the only one that takes an axiom evaluator,
// closes a state that has no index yet; registering (register_outcomes) stores what is new, and interning a label keeps
// its binding (intern_label). Without interning, the axiom step alone follows. Here are the steps over a successor's
// outcomes, one template for the environments where nature acts; the deterministic environment's steps over a successor
// state (find_successor, extend_successor, register_successor) are in
// tyr/planning/environments/deterministic/successors/successors.hpp. The generating functions, for every environment,
// name the environment they work in as their first template argument (Environment: what nature does once a transition is
// chosen) and give a transition's successor in that environment's shape (SuccessorOf). One function enumerates,
// for_each_successor: its options prune, reorder, pick and stop, and without options it gives every successor.

namespace tyr::planning
{

/// The successor of a transition in environment E: a deterministic one its successor state (SuccessorState); one where
/// nature acts a successor builder of that environment (SuccessorBuilder<E, Kind>: its outcomes, or in the general
/// environment its distributions of them). Either way its states are neither closed under the axioms nor registered.
template<typename E, typename Kind>
struct successor_of;

template<TaskKind Kind>
struct successor_of<DeterministicTag, Kind>
{
    using type = SuccessorState<Kind>;
};

template<NatureEnvironment E, TaskKind Kind>
struct successor_of<E, Kind>
{
    using type = SuccessorBuilder<E, Kind>;
};

template<Environment E, TaskKind Kind>
using SuccessorOf = typename successor_of<E, Kind>::type;

/// What an enumeration of a node's successors does beyond visiting each (for_each_successor), every member optional:
/// - `action`: only the bindings of this action (and then no end of an open action, no timed initial literals);
/// - `accept`: each candidate binding is inspected first, before its effects are checked and its successor generated; a
///   rejected one is not reported (pruning by label);
/// - `arrange`: called once every transition is known, with their labels (borrowed for the call) and `order` holding
///   their positions as enumerated; it rewrites `order` to the positions to generate, in the order to generate them (a
///   shuffle, one picked by a policy or at random, none). Without it nothing is buffered: each successor is generated as
///   its transition is found;
/// - `stop`: polled before the enumeration and before each candidate; true ends it.
template<TaskKind Kind>
struct SuccessorOptions : ActionBindingFilter<Kind>
{
    std::function<void(std::span<const TransitionLabel<Kind>> labels, std::vector<std::size_t>& order)> arrange;
};

/// Throws std::invalid_argument unless environment E gives the generator's task its exact successors (supports<E>): an
/// algorithm calls it once, when it is set up.
template<Environment E, TaskKind Kind>
void require_environment(const SuccessorGenerator<Kind>& generator);

/// Calls `callback` with each transition of `node` that `options` let through, and its successor in environment E: its
/// applicable action bindings (an instantaneous action applied, a durative one started), then, in a temporal task, the end
/// of each open action and the next timed initial literals, where they can happen. Nothing is closed under the axioms,
/// registered or interned (the steps that follow do that). The label is borrowed, valid during
/// the callback (intern_action_binding keeps its binding); the successor is written into one builder reused across the
/// transitions, which the callback may take (a deterministic one's state by moving its handle; another by urd::take).
/// False from the callback stops; whether every transition was visited. It must not be reentered for the same
/// generator.
template<Environment E, TaskKind Kind>
bool for_each_successor(SuccessorGenerator<Kind>& generator,
                        const std::type_identity_t<NodeBuilderView<Kind>>& node,
                        const std::type_identity_t<std::function<bool(const TransitionLabel<Kind>&, SuccessorOf<E, Kind>&)>>& callback,
                        const std::type_identity_t<SuccessorOptions<Kind>>& options = {});

/// Writes into `out` the successor of `node` by one known `transition` in environment E, without enumerating the node
/// (a plan replayed, a chosen action applied); whether the transition can happen (false: `out` holds nothing to read). A
/// deterministic `out` has its state, a builder of the node's repository (get_state_builder), written; any other is a
/// successor builder of that repository. Nothing is closed under the axioms or registered.
template<Environment E, TaskKind Kind>
bool generate_successor(SuccessorGenerator<Kind>& generator,
                        const std::type_identity_t<NodeBuilderView<Kind>>& node,
                        const std::type_identity_t<TransitionLabel<Kind>>& transition,
                        std::type_identity_t<SuccessorOf<E, Kind>>& out);

/// The lookup for a successor where nature acts: each outcome whose state is registered in `repository` already is given
/// that state's index and its derived atoms (find_state), so its axioms are not evaluated again.
template<NatureEnvironment E, TaskKind Kind>
void find_outcomes(StateRepository<Kind>& repository, SuccessorBuilder<E, Kind>& successor);

/// The axiom step for a successor where nature acts: closes under the axioms, in place, the state of each outcome that
/// has no index yet (builders of `repository`; one the lookup found is closed already), and marks as failed an outcome
/// in which an open durative action's over-all condition does not hold (a plan reaching it is invalid). Whether the
/// transition is applicable: if every outcome failed it is not, and the successor is left with nothing to pick from.
template<NatureEnvironment E, TaskKind Kind>
bool extend_outcomes(SuccessorGenerator<Kind>& generator,
                     const StateRepository<Kind>& repository,
                     AxiomEvaluator<Kind>& axiom_evaluator,
                     SuccessorBuilder<E, Kind>& successor);

/// Registering for a successor where nature acts: registers in `repository`, in place, the state of each outcome that
/// did not fail and has no index yet. The states hold their axiom closure (extend_outcomes): no axiom is evaluated here.
template<NatureEnvironment E, TaskKind Kind>
void register_outcomes(StateRepository<Kind>& repository, SuccessorBuilder<E, Kind>& successor);

/// Every step at once: the applicable successors of `node` (of `repository`) in an environment where nature acts, kept,
/// each a transition with its outcomes (in the general environment its distributions of them), their states closed
/// under the axioms. With `intern` (the default) the states are registered and each label's action binding is interned
/// (find_outcomes, extend_outcomes, register_outcomes, intern_label); without, nothing is: the states stay builders and
/// a borrowed binding a row of the label's own (extend_outcomes).
template<NatureEnvironment E, TaskKind Kind>
std::vector<OwnedSuccessorBuilderView<E, Kind>> get_successors(SuccessorGenerator<Kind>& generator,
                                                               StateRepository<Kind>& repository,
                                                               AxiomEvaluator<Kind>& axiom_evaluator,
                                                               const std::type_identity_t<NodeBuilderView<Kind>>& node,
                                                               bool intern = true);

/// Interns the action binding of the successor's label into the task's repository where it holds one of its own
/// (a borrowed binding copied, through a scratch row of `builder`); its outcome states stay as they are.
template<NatureEnvironment E, TaskKind Kind>
void intern_label(StateRepository<Kind>& repository, formalism::Builder& builder, SuccessorBuilder<E, Kind>& successor);

/// Empties what nature picks from in a successor being built: its outcomes, or in the general environment its
/// distributions (they go back to their pool). A successor with none is not applicable.
template<NatureEnvironment E, TaskKind Kind>
void clear_outcomes(SuccessorBuilder<E, Kind>& out)
{
    if constexpr (std::same_as<E, GeneralTag>)
        out.distributions.clear();
    else
        out.outcomes.clear();
}

/// Whether a successor being built is applicable: nature has something to pick from.
template<NatureEnvironment E, TaskKind Kind>
bool has_outcomes(const SuccessorBuilder<E, Kind>& out)
{
    if constexpr (std::same_as<E, GeneralTag>)
        return !out.distributions.empty();
    else
        return !out.outcomes.empty();
}

}

#endif
