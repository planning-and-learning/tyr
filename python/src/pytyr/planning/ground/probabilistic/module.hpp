// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_GROUND_PROBABILISTIC_MODULE_HPP_
#define TYR_PYTHON_PLANNING_GROUND_PROBABILISTIC_MODULE_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>

namespace tyr::planning
{

/// The probabilistic environment of ground tasks.
void bind_ground_probabilistic_module_definitions(nb::module_& m);

}  // namespace tyr::planning

#endif
