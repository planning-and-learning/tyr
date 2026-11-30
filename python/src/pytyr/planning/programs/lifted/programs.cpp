// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The bindings of the lifted Datalog programs, apart from the rest of the lifted module (module.cpp), so that no one
// source compiles both (brokkr's template rule T5).

#include "pytyr/planning/programs/lifted/programs.hpp"

#include "../../lifted/module.hpp"
#include "pytyr/module.hpp"

#include <nanobind/stl/pair.h>
#include <nanobind/stl/vector.h>
#include <tyr/formalism/planning/action_view.hpp>
#include <tyr/formalism/planning/axiom_view.hpp>
#include <tyr/formalism/planning/conditional_effect_view.hpp>
#include <tyr/formalism/planning/planning_task.hpp>
#include <tyr/formalism/predicate_view.hpp>
#include <tyr/formalism/repository.hpp>
#include <tyr/planning/programs/lifted/action.hpp>
#include <tyr/planning/programs/lifted/ground.hpp>
#include <urd/python/sequences/sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace nb = nanobind;

namespace tyr::planning
{

void bind_lifted_programs(nb::module_& m)
{
    using namespace nb::literals;
    using ApplicableProgram = ApplicableActionProgram;
    nb::class_<ApplicableProgram>(m, "ApplicableActionProgram")
        .def(nb::init<const formalism::PlanningTask<LiftedTag>&>(), "task"_a, nb::keep_alive<1, 2>())
        .def("datalog_program", nb::overload_cast<>(&ApplicableProgram::datalog_program), nb::rv_policy::reference_internal)
        .def("const_program_workspace", &ApplicableProgram::const_program_workspace, nb::rv_policy::reference_internal)
        .def(
            "conditional_effect_to_predicate_mapping",
            [](const ApplicableProgram& self)
            {
                using Key = std::pair<const formalism::ActionVariantView<LiftedTag>*, const formalism::ConditionalEffectView<LiftedTag>*>;
                using Entry = std::pair<Key, const formalism::PredicateView<formalism::DerivedTag>*>;
                auto result = urd::Store<urd::sequence<Entry>> {};
                for (const auto& [key, predicate] : self.conditional_effect_to_predicate_mapping())
                    result.emplace_back(Key { &key.first, &key.second }, &predicate);
                return result;
            },
            nb::rv_policy::reference_internal)
        .def(
            "predicate_to_action_mapping",
            [](const ApplicableProgram& self)
            {
                using Entry = std::pair<const formalism::PredicateView<formalism::DerivedTag>*, const formalism::ActionVariantView<LiftedTag>*>;
                auto result = urd::Store<urd::sequence<Entry>> {};
                for (const auto& [predicate, action] : self.predicate_to_action_mapping())
                    result.emplace_back(&predicate, &action);
                return result;
            },
            nb::rv_policy::reference_internal);

    nb::class_<GroundTaskProgram>(m, "GroundTaskProgram")
        .def(nb::init<const formalism::PlanningTask<LiftedTag>&>(), "task"_a, nb::keep_alive<1, 2>())
        .def("datalog_program", nb::overload_cast<>(&GroundTaskProgram::datalog_program), nb::rv_policy::reference_internal)
        .def("const_program_workspace", &GroundTaskProgram::const_program_workspace, nb::rv_policy::reference_internal)
        .def(
            "conditional_effect_to_predicate_mapping",
            [](const GroundTaskProgram& self)
            {
                using Key = std::pair<const formalism::ActionVariantView<LiftedTag>*, const formalism::ConditionalEffectView<LiftedTag>*>;
                using Entry = std::pair<Key, const formalism::PredicateView<formalism::DerivedTag>*>;
                auto result = urd::Store<urd::sequence<Entry>> {};
                for (const auto& [key, predicate] : self.conditional_effect_to_predicate_mapping())
                    result.emplace_back(Key { &key.first, &key.second }, &predicate);
                return result;
            },
            nb::rv_policy::reference_internal)
        .def(
            "predicate_to_action_mapping",
            [](const GroundTaskProgram& self)
            {
                using Entry = std::pair<const formalism::PredicateView<formalism::DerivedTag>*, const formalism::ActionVariantView<LiftedTag>*>;
                auto result = urd::Store<urd::sequence<Entry>> {};
                for (const auto& [predicate, action] : self.predicate_to_action_mapping())
                    result.emplace_back(&predicate, &action);
                return result;
            },
            nb::rv_policy::reference_internal)
        .def(
            "predicate_to_axiom_mapping",
            [](const GroundTaskProgram& self)
            {
                using Axioms = urd::Store<urd::sequence<const formalism::AxiomView<LiftedTag>*>>;
                using Entry = std::pair<const formalism::PredicateView<formalism::DerivedTag>*, Axioms>;
                auto result = urd::Store<urd::sequence<Entry>> {};
                for (const auto& [predicate, axioms] : self.predicate_to_axiom_mapping())
                {
                    auto views = Axioms {};
                    for (const auto& axiom : axioms)
                        views.push_back(&axiom);
                    result.emplace_back(&predicate, std::move(views));
                }
                return result;
            },
            nb::rv_policy::reference_internal);
}

}  // namespace tyr::planning
