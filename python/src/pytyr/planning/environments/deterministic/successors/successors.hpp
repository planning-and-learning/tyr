// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSORS_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSORS_HPP_

#include "pytyr/planning/environments/successors/successors.hpp"
#include "pytyr/planning/module.hpp"

#include <cstddef>
#include <nanobind/nanobind.h>
#include <nanobind/stl/function.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <span>
#include <stdexcept>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/environment.hpp>
#include <tyr/planning/environments/deterministic/plans/plan_view.hpp>
#include <tyr/planning/environments/deterministic/plans/plans.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_builder.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/successors.hpp>
#include <tyr/planning/nodes/unextended_node_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/successors/successor_generator.hpp>
#include <tyr/planning/successors/transition_view.hpp>
#include <urd/elements/view.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/formatting/formatter.hpp>

namespace tyr::planning
{

/// The deterministic successor (a transition's label and the node it reaches: what the environment writes, and what a
/// plan holds), a builder only (stored nowhere): its builder and its builder's views, borrowed and owned.
template<TaskKind Kind>
void bind_deterministic_successors(nb::module_& m)
{
    using Repository = StateRepository<Kind>;
    urd::python::bind_builder_kind<Successor<DeterministicTag, Kind>, Repository>(m);
    bind_environment_successor_serialization<DeterministicTag, Kind>();
}

/// The deterministic environment (the submodule `deterministic` of a task kind's module): its successor, one state per
/// transition, not registered (StateRepository.find and insert and
/// SuccessorGenerator.applicable do that, each its own step), and the environment, which generates.
template<TaskKind Kind>
void bind_deterministic_environment(nb::module_& m)
{
    using namespace nb::literals;
    using S = SuccessorBuilder<DeterministicTag, Kind>;
    using E = Environment<DeterministicTag, Kind>;

    nb::class_<E>(m, "Environment")
        .def(nb::init<SuccessorGeneratorPtr<Kind>, StateRepositoryPtr<Kind>, AxiomEvaluatorPtr<Kind>>(),
             "successor_generator"_a,
             "state_repository"_a,
             "axiom_evaluator"_a,
             "Raises ValueError unless the task fits the deterministic environment (no oneof and no probabilistic effects).")
        .def(nb::init<const TaskPtr<Kind>&>(), "task"_a, "Over services of its own, made for the task.")
        .def("successor_generator", &E::successor_generator)
        .def("state_repository", &E::state_repository)
        .def("axiom_evaluator", &E::axiom_evaluator)
        .def(
            "successors",
            [](E& self, const SourceForm<Kind>& node, bool insert)
            { return visit_source<Kind>(node, [&](const auto& from) { return self.successors(from, insert); }); },
            "node"_a,
            "insert"_a = true,
            "Every step at once: the successors of the transitions that can happen; "
            "registered unless `insert` is False; each label the successor's own.")
        .def(
            "for_each_successor",
            [](E& self,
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
            "Calls `visit` with each successor (the enumeration's, reused: valid during the call; its label borrowed until it is "
            "interned). A `visit` that returns None continues; one that returns False stops. "
            "The axioms are evaluated in a node's state unless it is given extended already (AxiomEvaluator.extend).")
        .def(
            "successor",
            [](E& self, const NodeForm<Kind>& node, const TransitionLabel<Kind>& transition) { return self.successor(urd::unpacked(node), transition); },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>())
        .def(
            "successor",
            [](E& self, const NodeForm<Kind>& node, const TransitionVariantChildView<Kind>& transition)
            { return self.successor(urd::unpacked(node), transition); },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>(),
            "The successor of one known transition (a plan replayed, a chosen action applied), or None where it cannot happen.")
        .def(
            "replay_transitions",
            [](E& self, const NodeForm<Kind>& node, const urd::Sequence<TransitionVariantChildView<Kind>>& transitions)
            {
                auto plan = replay_transitions(self,
                                               UnextendedNodeBuilderView<Kind>(urd::unpacked(node)),
                                               std::span<const TransitionVariantChildView<Kind>>(transitions));
                return urd::resolve(std::move(plan), *self.state_repository());
            },
            "node"_a,
            "transitions"_a,
            nb::keep_alive<0, 1>(),
            "The plan from `node` (registered) through known transitions (successors' labels), each successor "
            "registered; validated (each step can happen, the goal holds) and, of a temporal task, scheduled: its times and "
            "durations at the earliest schedule, its metric there. Raises ValueError where a step cannot happen or no schedule exists.");
}

}  // namespace tyr::planning

#endif
