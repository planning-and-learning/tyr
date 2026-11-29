// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_TASKS_LIFTED_TASK_HPP_
#define TYR_PYTHON_PLANNING_TASKS_LIFTED_TASK_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>

namespace tyr::planning
{

/// The lifted planning task and its grounding (tyr/planning/tasks/lifted/task.hpp, task_grounder.hpp).
void bind_lifted_task(nb::module_& m);

}  // namespace tyr::planning

#endif
