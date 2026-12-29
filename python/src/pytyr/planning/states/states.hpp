// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_STATES_STATES_HPP_
#define TYR_PYTHON_PLANNING_STATES_STATES_HPP_

#include "pytyr/formalism/conversions.hpp"
#include "pytyr/planning/module.hpp"

#include <memory>
#include <nanobind/nanobind.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <string>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_builder.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_view.hpp>
#include <tyr/planning/environments/general/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/successor_view.hpp>
#include <tyr/planning/environments/successors/successors.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/states/state_symbol_repository.hpp>
#include <tyr/planning/states/storages/policies/policy.hpp>
#include <tyr/planning/states/unextended_state_builder.hpp>
#include <tyr/planning/states/unextended_state_data.hpp>
#include <tyr/planning/successors/transition_view.hpp>
#include <tyr/planning/tasks/task.hpp>
#include <urd/elements/view.hpp>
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
    urd::python::bind_record<FactStorage<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_record<NumericStorage<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_record<UnextendedState<Kind>, StateRepository<Kind>>(m);
    // Its builder's view shared: with its interned view and its builder's (bind_record), the forms a node's state takes
    // (urd::child).
    urd::python::bind_view<SharedUnextendedStateBuilderView<Kind>>(m);
    // An extended state is made by AxiomEvaluator.extend only: its views, and its derived atoms'.
    urd::python::bind_builder_kind<AtomStorage<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_view<ExtendedStateBuilderView<Kind>>(m);
    urd::python::bind_view<OwnedExtendedStateBuilderView<Kind>>(m);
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
        .def(nb::new_(&T::create), "task"_a)
        .def("initial_node", &T::initial_node, "The initial node: the task's initial state, registered, and its metric.")
        // The lookup and interning of a successor of any environment, in place on the successor a callback gets (Environment.
        // for_each_successor): the lookup gives each of its states registered already its index;
        // interning registers its states and stores its label.
        .def("find", nb::overload_cast<SuccessorBuilder<DeterministicTag, Kind>&>(&T::template find<SuccessorBuilder<DeterministicTag, Kind>>), "successor"_a)
        .def("find",
             nb::overload_cast<SuccessorBuilder<NondeterministicTag, Kind>&>(&T::template find<SuccessorBuilder<NondeterministicTag, Kind>>),
             "successor"_a)
        .def("find", nb::overload_cast<SuccessorBuilder<ProbabilisticTag, Kind>&>(&T::template find<SuccessorBuilder<ProbabilisticTag, Kind>>), "successor"_a)
        .def("find", nb::overload_cast<SuccessorBuilder<GeneralTag, Kind>&>(&T::template find<SuccessorBuilder<GeneralTag, Kind>>), "successor"_a)
        .def(
            "insert",
            [](T& self, SuccessorBuilder<DeterministicTag, Kind>& successor) { return urd::resolve(self.insert(successor), self); },
            "successor"_a,
            nb::keep_alive<0, 1>(),
            "A deterministic successor interned, taken (the one given is left empty), owned (it keeps the repository alive).")
        .def("insert",
             nb::overload_cast<SuccessorBuilder<NondeterministicTag, Kind>&>(&T::template insert<NondeterministicTag>),
             "successor"_a,
             nb::keep_alive<0, 1>(),
             "A successor interned: the successor kept (the one given is left empty).")
        .def("insert",
             nb::overload_cast<SuccessorBuilder<ProbabilisticTag, Kind>&>(&T::template insert<ProbabilisticTag>),
             "successor"_a,
             nb::keep_alive<0, 1>(),
             "A successor interned: the successor kept (the one given is left empty).")
        .def("insert",
             nb::overload_cast<SuccessorBuilder<GeneralTag, Kind>&>(&T::template insert<GeneralTag>),
             "successor"_a,
             nb::keep_alive<0, 1>(),
             "A successor interned: the successor kept (the one given is left empty).")
        .def("worker_index", &T::worker_index)
        .def("layer", &T::layer)
        .def("state_symbol_repository",
             nb::overload_cast<>(&T::template get<StateSymbolRepository>, nb::const_),
             nb::rv_policy::reference_internal,
             "The state symbol repository it nests: where its states' timelines are stored, what they are read through.")
        .def("initial_state", [](T& self) { return self.share(self.initial_state()); })
        .def(
            "state_builder",
            [](const T& self) { return urd::clone(*self.state_builder()); },
            "A builder of a state of this repository, emptied: what a successor is written into.")
        .def(
            "registered_state",
            [](const T& self, urd::index<UnextendedState<Kind>> state_index) { return self.share(self.registered_state(state_index)); },
            "state_index"_a)
        .def("num_states", [](const T& self) { return self.template size<UnextendedState<Kind>>(); })
        .def("memory_usage", &T::memory_usage)
        .def(
            "create_state",
            [](T& self,
               const urd::Sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>& fluent_facts,
               const urd::Sequence<std::pair<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>, ygg::float_t>>& fterm_values)
            { return self.share(self.create_state(fluent_facts, fterm_values)); },
            "fluent_facts"_a,
            "fterm_values"_a)
        .def(
            "create_state",
            [](T& self,
               const urd::Sequence<formalism::FDRFactView<formalism::FluentTag>>& fluent_facts,
               const urd::Sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>& fterm_values)
            { return self.share(self.create_state(fluent_facts, fterm_values)); },
            "fluent_facts"_a,
            "fterm_values"_a)
        .def(
            "create_state",
            [](T& self,
               const urd::Sequence<urd::owning_view<formalism::FDRFact<formalism::FluentTag>, formalism::Repository>>& fluent_facts,
               const urd::Sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>& fterm_values)
            { return self.share(self.create_state(fluent_facts, fterm_values)); },
            "fluent_facts"_a,
            "fterm_values"_a);
}

}  // namespace tyr::planning

#endif
