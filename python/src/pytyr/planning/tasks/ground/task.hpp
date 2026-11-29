// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_TASKS_GROUND_TASK_HPP_
#define TYR_PYTHON_PLANNING_TASKS_GROUND_TASK_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>

namespace tyr::planning
{

/// The ground planning task (tyr/planning/tasks/ground/task.hpp).
void bind_ground_task(nb::module_& m);

}  // namespace tyr::planning

#endif
