// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_STATES_STATES_HPP_
#define TYR_PYTHON_PLANNING_STATES_STATES_HPP_

#include "pytyr/formalism/conversions.hpp"
#include "pytyr/planning/module.hpp"

#include <memory>
#include <nanobind/nanobind.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/vector.h>
#include <string>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_view.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_builder.hpp>
#include <tyr/planning/environments/general/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/successors.hpp>
#include <tyr/planning/states/state_builder.hpp>
#include <tyr/planning/states/state_data.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/states/storages/policies/policy.hpp>
#include <tyr/planning/successors/transition_view.hpp>
#include <tyr/planning/tasks/task.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/sequences/sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// The state records and their storages (S4): records, builders and views.
template<TaskKind Kind>
void bind_states(nb::module_& m)
{
    urd::python::bind_index<FactStorage<Kind>>(m);
    urd::python::bind_index<AtomStorage<Kind>>(m);
    urd::python::bind_index<NumericStorage<Kind>>(m);
    urd::python::bind_data<FactStorage<Kind>>(m);
    urd::python::bind_data<AtomStorage<Kind>>(m);
    urd::python::bind_data<NumericStorage<Kind>>(m);
    urd::python::bind_builder<FactStorage<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_builder<AtomStorage<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_builder<NumericStorage<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_view<FactStorageBuilderView<Kind>>(m);
    urd::python::bind_view<AtomStorageBuilderView<Kind>>(m);
    urd::python::bind_view<NumericStorageBuilderView<Kind>>(m);
    urd::python::bind_record<State<Kind>, StateRepository<Kind>>(m);
    // Its builder's view: with its interned view (bind_record), the forms a node's state takes (urd::child).
    urd::python::bind_view<StateBuilderView<Kind>>(m);
    urd::python::bind_view<SharedStateBuilderView<Kind>>(m);
    bind_state_serialization<Kind>();

    using namespace nb::literals;
    m.def(
        "reward",
        [](const StateForm<Kind>& from, const StateForm<Kind>& to) { return reward<Kind>(urd::unpacked(from), urd::unpacked(to)); },
        "from_state"_a,
        "to_state"_a,
        "What reaching `to_state` from `from_state` earns (PPDDL): the change of the task's (reward). Raises ValueError where "
        "the task has none.");
}

template<TaskKind Kind>
void bind_state_repository(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = StateRepository<Kind>;

    nb::class_<T>(m, name.c_str())  //
        .def(nb::new_(&T::create), "task"_a, "concurrent"_a = false)
        .def(
            "initial_node",
            [](T& self, AxiomEvaluator<Kind>& axiom_evaluator) { return self.initial_node(axiom_evaluator); },
            "axiom_evaluator"_a,
            "The initial node: the task's initial state, registered, and its metric.")
        // The lookup and interning of a successor of any environment, in place on the successor a callback gets (Environment.
        // for_each_successor): the lookup gives each of its states registered already its index and derived atoms;
        // interning registers its states (closed under the axioms: RuntimeError otherwise) and stores its label.
        .def(
            "find",
            [](T& self, SuccessorBuilder<DeterministicTag, Kind>& successor) { self.find(successor); },
            "successor"_a)
        .def(
            "find",
            [](T& self, SuccessorBuilder<NondeterministicTag, Kind>& successor) { self.find(successor); },
            "successor"_a)
        .def(
            "find",
            [](T& self, SuccessorBuilder<ProbabilisticTag, Kind>& successor) { self.find(successor); },
            "successor"_a)
        .def(
            "find",
            [](T& self, SuccessorBuilder<GeneralTag, Kind>& successor) { self.find(successor); },
            "successor"_a)
        .def(
            "insert",
            [](T& self, SuccessorBuilder<DeterministicTag, Kind>& successor) { return OwnedSuccessorBuilderView<DeterministicTag, Kind>(self.insert(successor), &self); },
            "successor"_a,
            nb::keep_alive<0, 1>(),
            "A deterministic successor interned, taken (the one given is left empty), owned (it keeps the repository alive).")
        .def(
            "insert",
            [](T& self, SuccessorBuilder<NondeterministicTag, Kind>& successor) { return self.insert(successor); },
            "successor"_a,
            nb::keep_alive<0, 1>(),
            "A successor interned: the successor kept (the one given is left empty).")
        .def(
            "insert",
            [](T& self, SuccessorBuilder<ProbabilisticTag, Kind>& successor) { return self.insert(successor); },
            "successor"_a,
            nb::keep_alive<0, 1>(),
            "A successor interned: the successor kept (the one given is left empty).")
        .def(
            "insert",
            [](T& self, SuccessorBuilder<GeneralTag, Kind>& successor) { return self.insert(successor); },
            "successor"_a,
            nb::keep_alive<0, 1>(),
            "A successor interned: the successor kept (the one given is left empty).")
        .def("worker_index", &T::worker_index)
        .def("layer", &T::layer)
        .def(
            "initial_state",
            [](T& self, AxiomEvaluator<Kind>& axiom_evaluator) { return self.share(self.initial_state(axiom_evaluator)); },
            "axiom_evaluator"_a)
        .def(
            "state_builder",
            [](const T& self) { return urd::clone(*self.state_builder()); },
            "A builder of a state of this repository, emptied: what a successor is written into.")
        .def(
            "registered_state",
            [](const T& self, urd::index<State<Kind>> state_index) { return self.share(self.registered_state(state_index)); },
            "state_index"_a)
        .def("is_concurrent", &T::is_concurrent)
        .def("num_states", [](const T& self) { return self.template size<State<Kind>>(); })
        .def("memory_usage", &T::memory_usage)
        .def(
            "create_state",
            [](T& self,
               AxiomEvaluator<Kind>& axiom_evaluator,
               const urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>>& fluent_facts,
               const urd::Store<urd::sequence<std::pair<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>, ygg::float_t>>>& fterm_values)
            { return self.share(self.create_state(axiom_evaluator, fluent_facts, fterm_values)); },
            "axiom_evaluator"_a,
            "fluent_facts"_a,
            "fterm_values"_a)
        .def(
            "create_state",
            [](T& self,
               AxiomEvaluator<Kind>& axiom_evaluator,
               const urd::Store<urd::sequence<formalism::FDRFactView<formalism::FluentTag>>>& fluent_facts,
               const urd::Store<urd::sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>>& fterm_values)
            { return self.share(self.create_state(axiom_evaluator, fluent_facts, fterm_values)); },
            "axiom_evaluator"_a,
            "fluent_facts"_a,
            "fterm_values"_a)
        .def(
            "create_state",
            [](T& self,
               AxiomEvaluator<Kind>& axiom_evaluator,
               const urd::Store<urd::sequence<urd::owning_view<formalism::FDRFact<formalism::FluentTag>, formalism::Repository>>>& fluent_facts,
               const urd::Store<urd::sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>>& fterm_values)
            { return self.share(self.create_state(axiom_evaluator, fluent_facts, fterm_values)); },
            "axiom_evaluator"_a,
            "fluent_facts"_a,
            "fterm_values"_a);
}

}  // namespace tyr::planning

#endif
