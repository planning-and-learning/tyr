// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/tasks/ground/task.hpp"

#include "pytyr/module.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/successors/monitor_program.hpp"
#include "tyr/planning/tasks/ground/task.hpp"

#include <boost/mp11.hpp>
#include <cstdint>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/string.h>
#include <yggdrasil/python/bindings.hpp>
#include <yggdrasil/python/serialization.hpp>

namespace tyr::planning
{

void bind_ground_task(nb::module_& m)
{
    auto task = nb::class_<Task<GroundTag>>(m, "Task")  //
                    .def("formalism_task", &Task<GroundTag>::formalism_task, nb::rv_policy::reference_internal)
                    .def("repository", &Task<GroundTag>::repository)
                    .def("task", &Task<GroundTag>::task)
                    .def("fdr_context", &Task<GroundTag>::fdr_context, nb::rv_policy::reference_internal)
                    .def(
                        "monitor_formula",
                        [](const Task<GroundTag>& self, const formalism::Constraint<GroundTag>& formula) { return self.monitors().formula(formula); },
                        nb::arg("formula"),
                        "A formula of its monitors (a MonitorEntry's), written as a formula over the state trajectory.")
                    .def(
                        "monitor_count",
                        [](const Task<GroundTag>& self) { return self.monitors().size(); },
                        "How many monitors its formulas over the state trajectory are (one per top-level conjunct).");
    ygg::add_print(task);
    ygg::python::bind_serialization(boost::mp11::mp_list<Task<GroundTag>> {});
}

}  // namespace tyr::planning
