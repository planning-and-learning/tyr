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
#include <nanobind/stl/vector.h>
#include <optional>
#include <span>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/monitors/monitor_program.hpp>
#include <tyr/planning/environments/general/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/environment.hpp>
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
SuccessorOptions<Kind> options_of(const std::optional<formalism::ActionVariantView<LiftedTag>>& action,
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
    // The successor record's index, record and views; its builder is the successor's (SuccessorBuilder<E, Kind>, bound as
    // SuccessorBuilder below: it carries its state repository).
    urd::python::bind_index<Successor<E, Kind>>(m);
    urd::python::bind_data<Successor<E, Kind>>(m);
    urd::python::bind_view<urd::index_view<Successor<E, Kind>, Repository>>(m);
    urd::python::bind_record_views<Successor<E, Kind>, Repository>(m);
    urd::python::bind_view<OwnedSuccessorBuilderView<E, Kind>>(m);
    urd::python::bind_view<OwnedSuccessorRecordView<E, Kind>>(m);
    bind_environment_successor_serialization<E, Kind>();
}

/// An environment in which nature acts (the submodules `nondeterministic`, `probabilistic` and `general` of a task
/// kind's module), its records and the environment: a successor is its label and its outcomes (in the general one its
/// distributions of them), their states neither closed under the axioms nor registered.
template<NatureEnvironment E, TaskKind Kind>
void bind_nature_environment(nb::module_& m)
{
    using namespace nb::literals;
    using S = SuccessorBuilder<E, Kind>;
    using Env = Environment<E, Kind>;

    bind_environment_successors<E, Kind>(m);

    nb::class_<S>(m, "SuccessorBuilder")
        .def(
            "view",
            [](const S& self) { return SuccessorBuilderView<E, Kind>(&self.builder, &self.repository()); },
            nb::keep_alive<0, 1>(),
            "Its record's builder read through its state repository: its label and its outcomes.");

    nb::class_<Env>(m, "Environment")
        .def(nb::init<SuccessorGeneratorPtr<Kind>, StateRepositoryPtr<Kind>, AxiomEvaluatorPtr<Kind>, MonitorProgramPtr<Kind>>(),
             "successor_generator"_a,
             "state_repository"_a,
             "axiom_evaluator"_a,
             "monitors"_a,
             "Raises ValueError unless the environment gives the task its exact successors.")
        .def("successor_generator", &Env::successor_generator)
        .def("state_repository", &Env::state_repository)
        .def("axiom_evaluator", &Env::axiom_evaluator)
        .def("monitors", &Env::monitors)
        .def(
            "successors",
            [](Env& self, const NodeForm<Kind>& node, bool insert) { return self.successors(urd::unpacked(node), insert); },
            "node"_a,
            "insert"_a = true,
            "Every step at once: the successors of the transitions that can happen, their states closed under the axioms; "
            "registered and their labels interned unless `insert` is False.")
        .def(
            "for_each_successor",
            [](Env& self,
               const NodeForm<Kind>& node,
               const nb::typed<nb::callable, std::optional<bool>(S&)>& visit,
               std::optional<formalism::ActionVariantView<LiftedTag>> action,
               const std::optional<nb::typed<nb::callable, bool(ActionBindingView<Kind>)>>& accept,
               const std::optional<nb::typed<nb::callable, std::vector<std::size_t>(std::vector<TransitionLabel<Kind>>)>>& arrange,
               const std::optional<nb::typed<nb::callable, bool()>>& stop)
            {
                return self.for_each_successor(
                    urd::unpacked(node),
                    [&](S& successor)
                    {
                        // Kept alive with the environment (its services), which a value read from it, kept past the call, needs.
                        const auto result = visit(nb::cast(&successor, nb::rv_policy::reference_internal, nb::find(&self)));
                        return result.is_none() || nb::cast<bool>(result);
                    },
                    options_of<Kind>(action, accept, arrange, stop));
            },
            "node"_a,
            "visit"_a,
            "action"_a = nb::none(),
            "accept"_a = nb::none(),
            "arrange"_a = nb::none(),
            "stop"_a = nb::none(),
            "Calls `visit` with each successor (the enumeration's builder, reused: valid during the call). A `visit` that "
            "returns None continues; one that returns False stops.")
        .def(
            "successor",
            [](Env& self, const NodeForm<Kind>& node, const TransitionLabel<Kind>& transition) { return self.successor(urd::unpacked(node), transition); },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>())
        .def(
            "successor",
            [](Env& self, const NodeForm<Kind>& node, const TransitionChildView<Kind>& transition) { return self.successor(urd::unpacked(node), transition); },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>(),
            "The successor of one known transition, without enumerating the node: one that cannot happen has nothing to pick "
            "from.")
        .def("initial_successor",
             &Env::initial_successor,
             nb::keep_alive<0, 1>(),
             "The task's initial distribution (PPDDL's probabilistic initial effects): a successor of kind INITIAL, each outcome "
             "with its probability (they sum to 1), nothing closed under the axioms or registered.");
}

}  // namespace tyr::planning

#endif
