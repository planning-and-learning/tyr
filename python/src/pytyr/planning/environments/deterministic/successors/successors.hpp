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
#include <nanobind/stl/vector.h>
#include <optional>
#include <span>
#include <stdexcept>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/monitors/monitor_program.hpp>
#include <tyr/planning/environments/deterministic/environment.hpp>
#include <tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp>
#include <tyr/planning/environments/deterministic/plans/plan_view.hpp>
#include <tyr/planning/environments/deterministic/plans/plans.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_builder.hpp>
#include <tyr/planning/environments/successors/successors.hpp>
#include <tyr/planning/nodes/node_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/successors/ground/successor_generator.hpp>
#include <tyr/planning/successors/lifted/successor_generator.hpp>
#include <tyr/planning/successors/transition_label.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>
#include <utility>
#include <variant>
#include <vector>

namespace tyr::planning
{

/// The deterministic environment (the submodule `deterministic` of a task kind's module): its successor, one state per
/// transition, neither closed under the axioms nor registered (StateRepository.find and insert, AxiomEvaluator.extend and
/// SuccessorGenerator.applicable do that, each its own step), and the environment, which generates.
template<TaskKind Kind>
void bind_deterministic_environment(nb::module_& m)
{
    using namespace nb::literals;
    using S = SuccessorBuilder<DeterministicTag, Kind>;
    using E = Environment<DeterministicTag, Kind>;

    nb::class_<S>(m, "SuccessorBuilder")
        .def_ro("accumulators", &S::accumulators)
        .def(
            "labeled_node",
            [](S& self) { return OwnedLabeledNodeBuilderView<Kind>(self.labeled_node(), &self.repository()); },
            "Without interning: its labeled node, its state as it is and its label its own (valid after the callback). It is "
            "consumed: its state becomes the node's.");

    nb::class_<E>(m, "Environment")
        .def(nb::init<SuccessorGeneratorPtr<Kind>, StateRepositoryPtr<Kind>, AxiomEvaluatorPtr<Kind>, MonitorProgramPtr<Kind>>(),
             "successor_generator"_a,
             "state_repository"_a,
             "axiom_evaluator"_a,
             "monitors"_a,
             "Raises ValueError unless the task fits the deterministic environment (no oneof and no probabilistic effects).")
        .def("successor_generator", &E::successor_generator)
        .def("state_repository", &E::state_repository)
        .def("axiom_evaluator", &E::axiom_evaluator)
        .def("monitors", &E::monitors)
        .def(
            "successors",
            [](E& self, const NodeForm<Kind>& node, bool insert) { return self.successors(urd::unpacked(node), insert); },
            "node"_a,
            "insert"_a = true,
            "Every step at once: the labeled nodes of the transitions that can happen, their states closed under the axioms; "
            "registered and their labels interned unless `insert` is False.")
        .def(
            "for_each_successor",
            [](E& self,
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
            "Calls `visit` with each successor (the enumeration's, reused: valid during the call; its label borrowed until it is "
            "interned). A `visit` that returns None continues; one that returns False stops.")
        .def(
            "successor",
            [](E& self, const NodeForm<Kind>& node, const TransitionLabel<Kind>& transition) -> std::optional<S>
            {
                auto result = self.successor(urd::unpacked(node), transition);
                if (result.state == nullptr)
                    return std::nullopt;
                return std::optional<S>(std::move(result));
            },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>())
        .def(
            "successor",
            [](E& self, const NodeForm<Kind>& node, const TransitionChildView<Kind>& transition) -> std::optional<S>
            {
                auto result = self.successor(urd::unpacked(node), transition);
                if (result.state == nullptr)
                    return std::nullopt;
                return std::optional<S>(std::move(result));
            },
            "node"_a,
            "transition"_a,
            nb::keep_alive<0, 1>(),
            "The successor of one known transition (a plan replayed, a chosen action applied), or None where it cannot happen.")
        .def(
            "replay_transitions",
            [](E& self, const NodeForm<Kind>& node, const std::vector<TransitionChildView<Kind>>& transitions)
            {
                auto stored = std::vector<urd::index<Transition>>();
                for (const auto& transition : transitions)
                {
                    if (!std::holds_alternative<TransitionView<Kind>>(transition.form()))
                        throw std::invalid_argument(
                            "replay_transitions: a transition is a labeled node's own, not stored: insert it first (StateRepository.insert).");
                    stored.push_back(std::get<TransitionView<Kind>>(transition.form()).index());
                }
                auto plan = replay_transitions(self, urd::unpacked(node).pack(), std::span<const urd::index<Transition>>(stored));
                return OwnedPlanBuilderView<DeterministicTag, Kind>(std::move(plan), self.state_repository().get());
            },
            "node"_a,
            "transitions"_a,
            nb::keep_alive<0, 1>(),
            "The plan from `node` (registered) through stored transitions (labeled nodes' labels, each with its case: branch), each successor "
            "registered; validated (each step can happen, the goal holds) and, of a temporal task, scheduled: its times and "
            "durations, and, where its metric depends on durations not fixed yet, its metric at a schedule minimizing it "
            "(schedule_optimal: proven). Raises ValueError where a step cannot happen or no schedule exists.");
}

}  // namespace tyr::planning

#endif
