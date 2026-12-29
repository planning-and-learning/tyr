// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSORS_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSORS_HPP_

#include "pytyr/planning/module.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <nanobind/nanobind.h>
#include <nanobind/stl/function.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <span>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/general/environment.hpp>
#include <tyr/planning/environments/general/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/environment.hpp>
#include <tyr/planning/environments/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/successors.hpp>
#include <tyr/planning/nodes/unextended_node_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/successors/successor_generator.hpp>
#include <tyr/planning/successors/transition_view.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/formatting/formatter.hpp>

namespace tyr::planning
{

/// `visit` of `node`, as the view C++ enumerates its transitions from: extended already, or not.
template<TaskKind Kind, typename Visit>
auto visit_source(const SourceForm<Kind>& node, const Visit& visit)
{
    if (const auto* extended = std::get_if<ExtendedNodeBuilderView<Kind>>(&node))
        return visit(*extended);
    const auto unextended = urd::unpacked(std::get<NodeForm<Kind>>(node));
    return visit(UnextendedNodeBuilderView<Kind>(unextended));
}

/// The options of an enumeration from Python's keywords (SuccessorOptions): the action to keep to, a test each candidate
/// binding passes first, a callable that arranges the transitions once all are known (given their labels, it returns the
/// positions to generate, in order), and a poll that ends it. The callables are borrowed for the call.
template<TaskKind Kind>
ActionBindingFilter<Kind> filter_of(const std::optional<formalism::ActionVariantView<LiftedTag>>& action,
                                    const std::optional<nb::typed<nb::callable, bool(ActionBindingView<Kind>)>>& accept,
                                    const std::optional<nb::typed<nb::callable, bool()>>& stop)
{
    auto filter = ActionBindingFilter<Kind> {};
    filter.action = action;
    if (accept)
        filter.accept = [&accept](ActionBindingView<Kind> binding) { return nb::cast<bool>((*accept)(binding)); };
    if (stop)
        filter.stop = [&stop] { return nb::cast<bool>((*stop)()); };
    return filter;
}

/// As filter_of, with `arrange`.
template<TaskKind Kind>
SuccessorOptions<Kind> options_of(const std::optional<formalism::ActionVariantView<LiftedTag>>& action,
                                  const std::optional<nb::typed<nb::callable, bool(ActionBindingView<Kind>)>>& accept,
                                  const std::optional<nb::typed<nb::callable, urd::Sequence<std::size_t>(urd::Sequence<TransitionLabel<Kind>>)>>& arrange,
                                  const std::optional<nb::typed<nb::callable, bool()>>& stop)
{
    auto options = SuccessorOptions<Kind> {};
    static_cast<ActionBindingFilter<Kind>&>(options) = filter_of<Kind>(action, accept, stop);
    if (arrange)
        options.arrange = [&arrange](std::span<const TransitionLabel<Kind>> labels, urd::Sequence<std::size_t>& order)
        { order = nb::cast<urd::Sequence<std::size_t>>((*arrange)(labels)); };
    return options;
}

/// A successor of environment E and its parts (its outcome nodes, and in the general environment its distributions),
/// builders only (stored nowhere), bound into that environment's submodule: their builders and their builders' views.
template<NatureEnvironment E, TaskKind Kind>
void bind_environment_successors(nb::module_& m)
{
    using Repository = StateRepository<Kind>;
    urd::python::bind_builder_kind<OutcomeNode<E, Kind>, Repository>(m);
    if constexpr (std::same_as<E, GeneralTag>)
        urd::python::bind_builder_kind<Distribution<Kind>, Repository>(m);
    // The successor's builder (what the environment writes: SuccessorBuilder) and its views.
    urd::python::bind_builder_kind<Successor<E, Kind>, Repository>(m);
    bind_environment_successor_serialization<E, Kind>();
}

/// An environment that lists a transition's outcomes (the submodules `nondeterministic` and `probabilistic` of a task
/// kind's module), its records and the environment: a successor is its label and its outcomes, their states not
/// registered.
template<OutcomeEnvironment E, TaskKind Kind>
void bind_nature_environment(nb::module_& m)
{
    using namespace nb::literals;
    using S = SuccessorBuilder<E, Kind>;
    using Env = Environment<E, Kind>;

    bind_environment_successors<E, Kind>(m);

    nb::class_<Env>(m, "Environment")
        .def(nb::init<SuccessorGeneratorPtr<Kind>, StateRepositoryPtr<Kind>, AxiomEvaluatorPtr<Kind>>(),
             "successor_generator"_a,
             "state_repository"_a,
             "axiom_evaluator"_a,
             "Raises ValueError unless the environment gives the task its exact successors.")
        .def(nb::init<const TaskPtr<Kind>&>(), "task"_a, "Over services of its own, made for the task.")
        .def("successor_generator", &Env::successor_generator)
        .def("state_repository", &Env::state_repository)
        .def("axiom_evaluator", &Env::axiom_evaluator)
        .def(
            "successors",
            [](Env& self, const SourceForm<Kind>& node, bool insert)
            { return visit_source<Kind>(node, [&](const auto& from) { return self.successors(from, insert); }); },
            "node"_a,
            "insert"_a = true,
            "Every step at once: the successors of the transitions that can happen; "
            "registered unless `insert` is False; each label the successor's own.")
        .def(
            "for_each_successor",
            [](Env& self,
               const SourceForm<Kind>& node,
               const nb::typed<nb::callable, std::optional<bool>(S&)>& visit,
               std::optional<formalism::ActionVariantView<LiftedTag>> action,
               const std::optional<nb::typed<nb::callable, bool(ActionBindingView<Kind>)>>& accept,
               const std::optional<nb::typed<nb::callable, urd::Sequence<std::size_t>(urd::Sequence<TransitionLabel<Kind>>)>>& arrange,
               const std::optional<nb::typed<nb::callable, bool()>>& stop)
            {
                const auto callback = [&](S& successor)
                {
                    // Kept alive with the environment (its services), which a value read from it, kept past the call, needs.
                    const auto result = visit(nb::cast(&successor, nb::rv_policy::reference_internal, nb::find(&self)));
                    return result.is_none() || nb::cast<bool>(result);
                };
                const auto options = options_of<Kind>(action, accept, arrange, stop);
                return visit_source<Kind>(node, [&](const auto& from) { return self.for_each_successor(from, callback, options); });
            },
            "node"_a,
            "visit"_a,
            "action"_a = nb::none(),
            "accept"_a = nb::none(),
            "arrange"_a = nb::none(),
            "stop"_a = nb::none(),
            "Calls `visit` with each successor (the enumeration's builder, reused: valid during the call). A `visit` that "
            "returns None continues; one that returns False stops. "
            "The axioms are evaluated in a node's state unless it is given extended already (AxiomEvaluator.extend).")
        .def(
            "successor",
            [](Env& self, const NodeForm<Kind>& node, const TransitionLabel<Kind>& transition) { return self.successor(urd::unpacked(node), transition); },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>())
        .def(
            "successor",
            [](Env& self, const NodeForm<Kind>& node, const TransitionVariantChildView<Kind>& transition)
            { return self.successor(urd::unpacked(node), transition); },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>(),
            "The successor of one known transition, without enumerating the node: one that cannot happen has nothing to pick "
            "from. The initial transition from the initial node gives the task's initial distribution (PPDDL's probabilistic "
            "initial effects): each outcome with its probability (they sum to 1); from any other node, ValueError.");
}

/// The general environment (the submodule `general` of a task kind's module), its records and the environment: each
/// successor of the kind its shape is, the deterministic, nondeterministic and probabilistic ones those submodules' (bound
/// before it).
template<TaskKind Kind>
void bind_general_environment(nb::module_& m)
{
    using namespace nb::literals;
    using Env = Environment<GeneralTag, Kind>;
    using Successors = GeneralSuccessors<Kind>;

    bind_environment_successors<GeneralTag, Kind>(m);

    nb::class_<Successors>(m, "Successors", "A node's successors, each in the list of its kind.")
        .def_ro("deterministic", &Successors::deterministic)
        .def_ro("nondeterministic", &Successors::nondeterministic)
        .def_ro("probabilistic", &Successors::probabilistic)
        .def_ro("general", &Successors::general);

    nb::class_<Env>(m, "Environment")
        .def(nb::init<SuccessorGeneratorPtr<Kind>, StateRepositoryPtr<Kind>, AxiomEvaluatorPtr<Kind>>(),
             "successor_generator"_a,
             "state_repository"_a,
             "axiom_evaluator"_a,
             "Raises ValueError unless the environment gives the task its exact successors.")
        .def(nb::init<const TaskPtr<Kind>&>(), "task"_a, "Over services of its own, made for the task.")
        .def("successor_generator", &Env::successor_generator)
        .def("state_repository", &Env::state_repository)
        .def("axiom_evaluator", &Env::axiom_evaluator)
        .def(
            "successors",
            [](Env& self, const SourceForm<Kind>& node, bool insert)
            { return visit_source<Kind>(node, [&](const auto& from) { return self.successors(from, insert); }); },
            "node"_a,
            "insert"_a = true,
            nb::keep_alive<0, 1>(),
            "Every step at once: the successors of the transitions that can happen, each in the list of its kind; "
            "registered unless `insert` is False; each label the successor's own.")
        .def(
            "for_each_successor",
            [](Env& self,
               const SourceForm<Kind>& node,
               const nb::typed<nb::callable, std::optional<bool>(GeneralSuccessorRef<Kind>)>& visit,
               std::optional<formalism::ActionVariantView<LiftedTag>> action,
               const std::optional<nb::typed<nb::callable, bool(ActionBindingView<Kind>)>>& accept,
               const std::optional<nb::typed<nb::callable, bool()>>& stop)
            {
                const auto callback = [&](auto& successor)
                {
                    // Kept alive with the environment (its services), which a value read from it, kept past the call, needs.
                    const auto result = visit(nb::cast(&successor, nb::rv_policy::reference_internal, nb::find(&self)));
                    return result.is_none() || nb::cast<bool>(result);
                };
                const auto options = filter_of<Kind>(action, accept, stop);
                return visit_source<Kind>(node, [&](const auto& from) { return self.for_each_successor(from, callback, options); });
            },
            "node"_a,
            "visit"_a,
            "action"_a = nb::none(),
            "accept"_a = nb::none(),
            "stop"_a = nb::none(),
            "Calls `visit` with each successor as the builder of its kind (the enumeration's, reused: valid during the call). A "
            "`visit` that returns None continues; one that returns False stops. "
            "The axioms are evaluated in a node's state unless it is given extended already (AxiomEvaluator.extend).")
        .def(
            "successor",
            [](Env& self, const NodeForm<Kind>& node, const TransitionLabel<Kind>& transition) { return self.successor(urd::unpacked(node), transition); },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>())
        .def(
            "successor",
            [](Env& self, const NodeForm<Kind>& node, const TransitionVariantChildView<Kind>& transition)
            { return self.successor(urd::unpacked(node), transition); },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>(),
            "The successor of one known transition, as the builder of its kind, without enumerating the node; None where it "
            "cannot happen. The initial transition from the initial node gives the task's initial distribution (PPDDL's "
            "probabilistic initial effects); from any other node, ValueError.");
}

}  // namespace tyr::planning

#endif
