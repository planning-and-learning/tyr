// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/ground/deterministic/gbfs_lazy/module.hpp"

#include "pytyr/module.hpp"
#include "pytyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp"

namespace tyr::planning::gbfs_lazy
{

void bind_ground_module_definitions(nb::module_& m) { bind_module_definitions_impl<GroundTag>(m); }

}  // namespace tyr::planning::gbfs_lazy
