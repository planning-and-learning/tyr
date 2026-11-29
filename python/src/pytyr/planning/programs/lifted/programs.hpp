// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_PROGRAMS_LIFTED_PROGRAMS_HPP_
#define TYR_PYTHON_PLANNING_PROGRAMS_LIFTED_PROGRAMS_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>

namespace tyr::planning
{

/// The Datalog programs of lifted tasks only (tyr/planning/programs/lifted).
void bind_lifted_programs(nb::module_& m);

}  // namespace tyr::planning

#endif
