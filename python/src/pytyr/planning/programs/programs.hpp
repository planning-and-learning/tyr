// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_PROGRAMS_PROGRAMS_HPP_
#define TYR_PYTHON_PLANNING_PROGRAMS_PROGRAMS_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/stl/pair.h>
#include <tyr/formalism/datalog/rule_view.hpp>
#include <tyr/formalism/planning/planning_task.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/programs/axiom.hpp>
#include <tyr/planning/programs/rpg.hpp>
#include <urd/python/sequences/sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning
{

/// The Datalog programs of a task of either kind (tyr/planning/programs): of its axioms and of its relaxed planning graph.
template<TaskKind Kind>
void bind_programs(nb::module_& m)
{
    using namespace nb::literals;

    using AxiomProgram = AxiomEvaluatorProgram<Kind>;
    nb::class_<AxiomProgram>(m, "AxiomEvaluatorProgram")
        .def(nb::init<const formalism::PlanningTask<Kind>&>(), "task"_a, nb::keep_alive<1, 2>())
        .def("datalog_program", nb::overload_cast<>(&AxiomProgram::datalog_program), nb::rv_policy::reference_internal)
        .def("const_program_workspace", &AxiomProgram::const_program_workspace, nb::rv_policy::reference_internal);

    using RelaxedProgram = RPGProgram<Kind>;
    nb::class_<RelaxedProgram>(m, "RPGProgram")
        .def(nb::init<const formalism::PlanningTask<Kind>&, CostMode>(), "task"_a, "cost_mode"_a = CostMode::UNIT, nb::keep_alive<1, 2>())
        .def("datalog_program", nb::overload_cast<>(&RelaxedProgram::datalog_program), nb::rv_policy::reference_internal)
        .def("goal", &RelaxedProgram::goal)
        .def("rule_to_action_mapping",
             [](const RelaxedProgram& self)
             {
                 const auto& repository = self.datalog_program().program_repository();
                 using Entry = std::pair<formalism::RuleView<Kind>, typename RelaxedProgram::Action>;
                 auto result = urd::Store<urd::sequence<Entry>> {};
                 for (const auto& [rule, actions] : self.rule_to_action_mapping())
                     for (const auto action : actions)
                         result.emplace_back(urd::resolve(rule, repository), action);
                 return result;
             });
}

}  // namespace tyr::planning

#endif
