// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/lifted/deterministic/iw/module.hpp"

#include "pytyr/module.hpp"
#include "pytyr/planning/environments/deterministic/algorithms/iw.hpp"

namespace tyr::planning::iw
{

void bind_lifted_module_definitions(nb::module_& m) { bind_module_definitions_impl<LiftedTag>(m); }

}  // namespace tyr::planning::iw
