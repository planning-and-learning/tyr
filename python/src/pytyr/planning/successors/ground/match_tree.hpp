// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_HPP_
#define TYR_PYTHON_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>

namespace tyr::planning
{

/// The records of the ground match trees (tyr/planning/successors/ground/match_tree).
void bind_match_tree(nb::module_& m);

}  // namespace tyr::planning

#endif
