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

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSORS_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSORS_HPP_

#include "pytyr/planning/environments/successors/successors.hpp"
#include "pytyr/planning/module.hpp"

#include <cstddef>
#include <nanobind/nanobind.h>
#include <nanobind/stl/function.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <stdexcept>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_state.hpp>
#include <tyr/planning/environments/deterministic/successors/successors.hpp>
#include <tyr/planning/environments/successors/successors.hpp>
#include <tyr/planning/nodes/node_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/successors/ground/successor_generator.hpp>
#include <tyr/planning/successors/lifted/successor_generator.hpp>
#include <tyr/planning/successors/transition_label.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>
#include <vector>

namespace tyr::planning
{

/// The deterministic successor state of `node` by `binding`, interned or borrowed, in a builder taken from the node's
/// repository: neither closed under the axioms nor registered (find_successor, extend_successor, register_successor).
template<TaskKind Kind, formalism::ActionRowViewConcept Binding>
SuccessorState<Kind> successor_state_of(SuccessorGenerator<Kind>& generator, const NodeBuilderView<Kind>& node, Binding binding)
{
    auto result = SuccessorState<Kind> { ::tyr::planning::get_state_builder(node.context()), 0, StateDelta {} };
    result.auxiliary_value = generator.generate_successor_state(node, binding, *result.state, result.delta);
    return result;
}

/// `successor_state`, unless making a node consumed it already (ValueError).
template<TaskKind Kind>
SuccessorState<Kind>& unconsumed(SuccessorState<Kind>& successor_state)
{
    if (successor_state.state == nullptr)
        throw std::invalid_argument("the successor state was consumed: register_successor or successor_node made its node.");
    return successor_state;
}

/// The deterministic environment (the submodule `deterministic` of a task kind's module): one successor state per
/// transition, neither closed under the axioms nor registered (find_successor, extend_successor and register_successor
/// do that, each its own step).
template<TaskKind Kind>
void bind_deterministic_environment(nb::module_& m)
{
    using namespace nb::literals;
    using T = SuccessorGenerator<Kind>;

    nb::class_<SuccessorState<Kind>>(m, "SuccessorState")
        .def_ro("auxiliary_value", &SuccessorState<Kind>::auxiliary_value)
        .def_ro("delta", &SuccessorState<Kind>::delta);

    // The deterministic steps, on the successor state in place: the lookup (whether its state is registered already; it
    // then has that state's index and derived atoms), the axiom step (unless the lookup found it), and its node, with
    // interning (register_successor) or without (successor_node). Making the node consumes the successor state.
    m.def(
        "find_successor",
        [](StateRepository<Kind>& repository, const NodeBuilderView<Kind>& node, SuccessorState<Kind>& successor_state)
        { return tyr::planning::find_successor(repository, node, unconsumed(successor_state)); },
        "repository"_a,
        "node"_a,
        "successor_state"_a);
    m.def(
        "extend_successor",
        [](AxiomEvaluator<Kind>& axiom_evaluator, const NodeBuilderView<Kind>& node, SuccessorState<Kind>& successor_state)
        { tyr::planning::extend_successor(axiom_evaluator, node, unconsumed(successor_state)); },
        "axiom_evaluator"_a,
        "node"_a,
        "successor_state"_a);
    m.def(
        "register_successor",
        [](StateRepository<Kind>& repository, const NodeBuilderView<Kind>& node, SuccessorState<Kind>& successor_state)
        { return OwnedNodeBuilderView<Kind>(tyr::planning::register_successor(repository, node, unconsumed(successor_state)), &repository); },
        "repository"_a,
        "node"_a,
        "successor_state"_a);
    m.def(
        "successor_node",
        [](const NodeBuilderView<Kind>& node, SuccessorState<Kind>& successor_state)
        { return OwnedNodeBuilderView<Kind>(tyr::planning::successor_node(node, unconsumed(successor_state)), &node.context()); },
        "node"_a,
        "successor_state"_a);

    m.def(
        "require",
        [](const T& generator) { tyr::planning::require_environment<DeterministicTag>(generator); },
        "generator"_a,
        "Raises ValueError unless the generator's task has neither oneof nor probabilistic effects.");
    // Every step at once: labeled nodes, their states closed under the axioms; registered and their labels interned unless
    // `intern` is False.
    m.def(
        "get_successors",
        [](T& generator, StateRepository<Kind>& repository, AxiomEvaluator<Kind>& axiom_evaluator, const NodeBuilderView<Kind>& node, bool intern)
        { return tyr::planning::get_successors<DeterministicTag>(generator, repository, axiom_evaluator, node, intern); },
        "generator"_a,
        "repository"_a,
        "axiom_evaluator"_a,
        "node"_a,
        "intern"_a = true);
    // The successor state is the enumeration's, reused across the transitions: valid during the callback, which may make
    // its node (register_successor, successor_node: its state is then taken).
    m.def(
        "for_each_successor",
        [](T& generator,
           const NodeBuilderView<Kind>& node,
           const nb::typed<nb::callable, bool(TransitionLabel<Kind>, SuccessorState<Kind>&)>& callback,
           std::optional<formalism::ActionView<LiftedTag>> action,
           const std::optional<nb::typed<nb::callable, bool(ActionBindingView<Kind>)>>& accept,
           const std::optional<nb::typed<nb::callable, std::vector<std::size_t>(std::vector<TransitionLabel<Kind>>)>>& arrange,
           const std::optional<nb::typed<nb::callable, bool()>>& stop)
        {
            return tyr::planning::for_each_successor<DeterministicTag>(
                generator,
                node,
                [&](const TransitionLabel<Kind>& transition, SuccessorState<Kind>& successor)
                { return nb::cast<bool>(callback(transition, nb::cast(&successor, nb::rv_policy::reference))); },
                options_of<Kind>(action, accept, arrange, stop));
        },
        "generator"_a,
        "node"_a,
        "callback"_a,
        "action"_a = nb::none(),
        "accept"_a = nb::none(),
        "arrange"_a = nb::none(),
        "stop"_a = nb::none());
    // One known transition, without enumerating the node: by its label, or by an action binding of either form, interned
    // or borrowed (a label's is the form its kind enumerates).
    m.def(
        "generate_successor",
        [](T& generator, const NodeBuilderView<Kind>& node, const TransitionLabel<Kind>& transition)
        {
            auto result = SuccessorState<Kind> { ::tyr::planning::get_state_builder(node.context()), 0, StateDelta {} };
            tyr::planning::generate_successor<DeterministicTag>(generator, node, transition, result);
            return result;
        },
        "generator"_a,
        "node"_a,
        "transition"_a);
    m.def(
        "generate_successor",
        [](T& generator, const NodeBuilderView<Kind>& node, formalism::ActionRowView binding) { return successor_state_of(generator, node, binding); },
        "generator"_a,
        "node"_a,
        "binding"_a);
    m.def(
        "generate_successor",
        [](T& generator, const NodeBuilderView<Kind>& node, formalism::ActionRowBuilderView binding) { return successor_state_of(generator, node, binding); },
        "generator"_a,
        "node"_a,
        "binding"_a);
}

}  // namespace tyr::planning

#endif
