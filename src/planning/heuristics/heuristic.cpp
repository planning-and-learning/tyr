// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/heuristic.hpp"

#include "tyr/formalism/repository.hpp"
#include "tyr/planning/states/state_repository.hpp"

namespace tyr::planning
{

template class Heuristic<GroundTag>;
template class Heuristic<LiftedTag>;

}
