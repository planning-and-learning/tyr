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
        .def("get_datalog_program", nb::overload_cast<>(&AxiomProgram::get_datalog_program), nb::rv_policy::reference_internal)
        .def("get_const_program_workspace", &AxiomProgram::get_const_program_workspace, nb::rv_policy::reference_internal);

    using RelaxedProgram = RPGProgram<Kind>;
    nb::class_<RelaxedProgram>(m, "RPGProgram")
        .def(nb::init<const formalism::PlanningTask<Kind>&, CostMode>(), "task"_a, "cost_mode"_a = CostMode::UNIT, nb::keep_alive<1, 2>())
        .def("get_datalog_program", nb::overload_cast<>(&RelaxedProgram::get_datalog_program), nb::rv_policy::reference_internal)
        .def("get_goal", &RelaxedProgram::get_goal)
        .def("get_rule_to_action_mapping",
             [](const RelaxedProgram& self)
             {
                 const auto& repository = self.get_datalog_program().get_program_repository();
                 using Entry = std::pair<formalism::RuleView<Kind>, typename RelaxedProgram::Action>;
                 auto result = urd::Store<urd::sequence<Entry>> {};
                 for (const auto& [rule, actions] : self.get_rule_to_action_mapping())
                     for (const auto action : actions)
                         result.emplace_back(urd::resolve(rule, repository), action);
                 return result;
             });
}

}  // namespace tyr::planning

#endif
