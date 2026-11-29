// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/lifted/deterministic/gbfs_lazy/module.hpp"

#include "pytyr/module.hpp"
#include "pytyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp"

namespace tyr::planning::gbfs_lazy
{

void bind_lifted_module_definitions(nb::module_& m) { bind_module_definitions_impl<LiftedTag>(m); }

}  // namespace tyr::planning::gbfs_lazy
