// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_LIFTED_DETERMINISTIC_MODULE_HPP_
#define TYR_PYTHON_PLANNING_LIFTED_DETERMINISTIC_MODULE_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>

namespace tyr::planning
{

/// The deterministic environment of lifted tasks, and a submodule per search algorithm.
void bind_lifted_deterministic_module_definitions(nb::module_& m);

}  // namespace tyr::planning

#endif
