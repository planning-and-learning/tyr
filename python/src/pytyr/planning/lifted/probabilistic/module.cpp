// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/lifted/probabilistic/module.hpp"

#include "pytyr/formalism/conversions.hpp"
#include "pytyr/module.hpp"
#include "pytyr/planning/environments/successors/successors.hpp"

namespace tyr::planning
{

void bind_lifted_probabilistic_module_definitions(nb::module_& m) { bind_nature_environment<ProbabilisticTag, LiftedTag>(m); }

}  // namespace tyr::planning
