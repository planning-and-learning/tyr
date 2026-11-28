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

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSORS_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSORS_HPP_

#include "pytyr/planning/module.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <nanobind/nanobind.h>
#include <nanobind/stl/function.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <span>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/general/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/successors.hpp>
#include <tyr/planning/nodes/node_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/successors/ground/successor_generator.hpp>
#include <tyr/planning/successors/lifted/successor_generator.hpp>
#include <tyr/planning/successors/transition_label.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>
#include <utility>
#include <vector>

namespace tyr::planning
{

/// The options of an enumeration from Python's keywords (SuccessorOptions): the action to keep to, a test each candidate
/// binding passes first, a callable that arranges the transitions once all are known (given their labels, it returns the
/// positions to generate, in order), and a poll that ends it. The callables are borrowed for the call.
template<TaskKind Kind>
SuccessorOptions<Kind> options_of(const std::optional<formalism::ActionView<LiftedTag>>& action,
                                  const std::optional<nb::typed<nb::callable, bool(ActionBindingView<Kind>)>>& accept,
                                  const std::optional<nb::typed<nb::callable, std::vector<std::size_t>(std::vector<TransitionLabel<Kind>>)>>& arrange,
                                  const std::optional<nb::typed<nb::callable, bool()>>& stop)
{
    auto options = SuccessorOptions<Kind> {};
    options.action = action;
    if (accept)
        options.accept = [&accept](ActionBindingView<Kind> binding) { return nb::cast<bool>((*accept)(binding)); };
    if (arrange)
        options.arrange = [&arrange](std::span<const TransitionLabel<Kind>> labels, std::vector<std::size_t>& order)
        { order = nb::cast<std::vector<std::size_t>>((*arrange)(std::vector<TransitionLabel<Kind>>(labels.begin(), labels.end()))); };
    if (stop)
        options.stop = [&stop] { return nb::cast<bool>((*stop)()); };
    return options;
}

/// A successor of environment E and its parts (its outcome nodes, and in the general environment its distributions), as
/// records (S4), bound into that environment's submodule: their records, builders and views, each borrowed view bound
/// before the owned one, which lends it.
template<NatureEnvironment E, TaskKind Kind>
void bind_environment_successors(nb::module_& m)
{
    using Repository = StateRepository<Kind>;
    urd::python::bind_record<OutcomeNode<E, Kind>, Repository>(m);
    urd::python::bind_record_views<OutcomeNode<E, Kind>, Repository>(m);
    if constexpr (std::same_as<E, GeneralTag>)
    {
        urd::python::bind_record<Distribution<Kind>, Repository>(m);
        urd::python::bind_record_views<Distribution<Kind>, Repository>(m);
    }
    urd::python::bind_record<Successor<E, Kind>, Repository>(m);
    urd::python::bind_record_views<Successor<E, Kind>, Repository>(m);
    urd::python::bind_view<OwnedSuccessorBuilderView<E, Kind>>(m);
    urd::python::bind_view<OwnedSuccessorRecordView<E, Kind>>(m);
    bind_environment_successor_serialization<E, Kind>();
}

/// An environment in which nature acts (the submodules `nondeterministic`, `probabilistic` and `general` of a task
/// kind's module), its functions and records: a successor is its label and its outcomes (in the general one its
/// distributions of them), their states neither closed under the axioms nor registered (register_outcomes is its axiom
/// step).
template<NatureEnvironment E, TaskKind Kind>
void bind_nature_environment(nb::module_& m)
{
    using namespace nb::literals;
    using T = SuccessorGenerator<Kind>;

    bind_environment_successors<E, Kind>(m);

    // A successor: owned (its outcome states builders of the node's repository), or borrowed during for_each_successor's
    // callback (valid only there).
    const auto owned = [](const NodeBuilderView<Kind>& node, SuccessorBuilder<E, Kind> successor)
    { return OwnedSuccessorBuilderView<E, Kind>(std::move(successor), &node.context()); };

    m.def(
        "require",
        [](const T& generator) { tyr::planning::require_environment<E>(generator); },
        "generator"_a,
        "Raises ValueError unless this environment gives the generator's task its exact successors.");
    m.def(
        "get_successors",
        [](T& generator, StateRepository<Kind>& repository, AxiomEvaluator<Kind>& axiom_evaluator, const NodeBuilderView<Kind>& node, bool intern)
        { return tyr::planning::get_successors<E>(generator, repository, axiom_evaluator, node, intern); },
        "generator"_a,
        "repository"_a,
        "axiom_evaluator"_a,
        "node"_a,
        "intern"_a = true);
    m.def(
        "for_each_successor",
        [](T& generator,
           const NodeBuilderView<Kind>& node,
           const nb::typed<nb::callable, bool(TransitionLabel<Kind>, SuccessorBuilderView<E, Kind>)>& callback,
           std::optional<formalism::ActionView<LiftedTag>> action,
           const std::optional<nb::typed<nb::callable, bool(ActionBindingView<Kind>)>>& accept,
           const std::optional<nb::typed<nb::callable, std::vector<std::size_t>(std::vector<TransitionLabel<Kind>>)>>& arrange,
           const std::optional<nb::typed<nb::callable, bool()>>& stop)
        {
            return tyr::planning::for_each_successor<E>(
                generator,
                node,
                [&](const TransitionLabel<Kind>& transition, SuccessorBuilder<E, Kind>& successor)
                { return nb::cast<bool>(callback(transition, urd::resolve(std::as_const(successor), node.context()))); },
                options_of<Kind>(action, accept, arrange, stop));
        },
        "generator"_a,
        "node"_a,
        "callback"_a,
        "action"_a = nb::none(),
        "accept"_a = nb::none(),
        "arrange"_a = nb::none(),
        "stop"_a = nb::none());
    // One known transition, without enumerating the node. Each gives the successor whether or not the transition can
    // happen: one that cannot has nothing to pick from.
    m.def(
        "generate_successor",
        [owned](T& generator, const NodeBuilderView<Kind>& node, const TransitionLabel<Kind>& transition)
        {
            auto successor = SuccessorBuilder<E, Kind>();
            tyr::planning::generate_successor<E>(generator, node, transition, successor);
            return owned(node, std::move(successor));
        },
        "generator"_a,
        "node"_a,
        "transition"_a);
    m.def(
        "generate_successor",
        [owned](T& generator, const NodeBuilderView<Kind>& node, formalism::ActionRowView binding)
        {
            auto successor = SuccessorBuilder<E, Kind>();
            generator.template generate_successor<E>(node, binding, successor);
            return owned(node, std::move(successor));
        },
        "generator"_a,
        "node"_a,
        "binding"_a);
    m.def(
        "generate_successor",
        [owned](T& generator, const NodeBuilderView<Kind>& node, formalism::ActionRowBuilderView binding)
        {
            auto successor = SuccessorBuilder<E, Kind>();
            generator.template generate_successor<E>(node, binding, successor);
            return owned(node, std::move(successor));
        },
        "generator"_a,
        "node"_a,
        "binding"_a);
    m.def(
        "generate_end_successor",
        [owned](T& generator, const NodeBuilderView<Kind>& node, std::uint32_t open)
        {
            auto successor = SuccessorBuilder<E, Kind>();
            generator.template generate_end_successor<E>(node, open, successor);
            return owned(node, std::move(successor));
        },
        "generator"_a,
        "node"_a,
        "open"_a);
    m.def(
        "generate_timed_literal_successor",
        [owned](T& generator, const NodeBuilderView<Kind>& node)
        {
            auto successor = SuccessorBuilder<E, Kind>();
            generator.template generate_timed_literal_successor<E>(node, successor);
            return owned(node, std::move(successor));
        },
        "generator"_a,
        "node"_a);
    // The three steps. A successor from Python is read through a view, so each step gives a copy: the lookup's has the index
    // and the derived atoms of each outcome state that is registered already; the axiom step's has the others closed under
    // the axioms (None where every outcome failed: the transition is not applicable); registering's has them registered.
    m.def(
        "find_outcomes",
        [](StateRepository<Kind>& repository, const SuccessorBuilderView<E, Kind>& successor)
        {
            auto found = urd::clone(successor).release();
            tyr::planning::find_outcomes(repository, found);
            return OwnedSuccessorBuilderView<E, Kind>(std::move(found), &repository);
        },
        "repository"_a,
        "successor"_a);
    m.def(
        "extend_outcomes",
        [](T& generator,
           AxiomEvaluator<Kind>& axiom_evaluator,
           const SuccessorBuilderView<E, Kind>& successor) -> std::optional<OwnedSuccessorBuilderView<E, Kind>>
        {
            auto extended = urd::clone(successor).release();
            if (!tyr::planning::extend_outcomes(generator, successor.context(), axiom_evaluator, extended))
                return std::nullopt;
            return OwnedSuccessorBuilderView<E, Kind>(std::move(extended), &successor.context());
        },
        "generator"_a,
        "axiom_evaluator"_a,
        "successor"_a);
    m.def(
        "register_outcomes",
        [](StateRepository<Kind>& repository, const SuccessorBuilderView<E, Kind>& successor)
        {
            auto registered = urd::clone(successor).release();
            tyr::planning::register_outcomes(repository, registered);
            return OwnedSuccessorBuilderView<E, Kind>(std::move(registered), &repository);
        },
        "repository"_a,
        "successor"_a);
    m.def(
        "intern_label",
        [](StateRepository<Kind>& repository, const SuccessorBuilderView<E, Kind>& successor)
        {
            auto interned = urd::clone(successor).release();
            auto builder = formalism::Builder {};
            tyr::planning::intern_label(repository, builder, interned);
            return OwnedSuccessorBuilderView<E, Kind>(std::move(interned), &repository);
        },
        "repository"_a,
        "successor"_a);
}

}  // namespace tyr::planning

#endif
