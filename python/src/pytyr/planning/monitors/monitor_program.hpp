// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_MONITORS_MONITOR_PROGRAM_HPP_
#define TYR_PYTHON_PLANNING_MONITORS_MONITOR_PROGRAM_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/stl/shared_ptr.h>
#include <string>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/monitors/monitor_program.hpp>
#include <tyr/planning/tasks/task.hpp>
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
void bind_monitor_program(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = MonitorProgram<Kind>;

    nb::class_<T>(m, name.c_str())
        .def(nb::new_(&T::create), "task"_a, "execution_context"_a)
        .def("make_worker", &T::make_worker, "execution_context"_a)
        .def("task", &T::task)
        .def("empty", &T::empty, "Whether there is nothing to monitor: no formula over the state trajectory and no precondition preference.")
        .def("__len__", &T::size, "How many monitors its formulas over the state trajectory are (one per top-level conjunct).");
}

}  // namespace tyr::planning

#endif
