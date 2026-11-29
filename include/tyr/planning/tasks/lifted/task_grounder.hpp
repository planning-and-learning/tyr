// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_TASKS_LIFTED_TASK_GROUNDER_HPP_
#define TYR_PLANNING_TASKS_LIFTED_TASK_GROUNDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/tasks/lifted/task_grounder_decl.hpp"

#include <yggdrasil/execution/declarations.hpp>

namespace tyr::planning
{

GroundTaskInstantiationResult instantiate_ground_task(Task<LiftedTag>& lifted_task,
                                                      ygg::ExecutionContext& execution_context,
                                                      const GroundTaskInstantiationOptions& options = GroundTaskInstantiationOptions());

}

#endif
