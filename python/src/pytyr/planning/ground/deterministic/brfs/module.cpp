// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/ground/deterministic/brfs/module.hpp"

#include "pytyr/module.hpp"
#include "pytyr/planning/environments/deterministic/algorithms/brfs.hpp"

namespace tyr::planning::brfs
{

void bind_ground_module_definitions(nb::module_& m) { bind_module_definitions_impl<GroundTag>(m); }

}  // namespace tyr::planning::brfs
