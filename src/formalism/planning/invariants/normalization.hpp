// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INVARIANTS_NORMALIZATION_HPP_
#define TYR_FORMALISM_PLANNING_INVARIANTS_NORMALIZATION_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/invariant_builder.hpp"

#include <urd/elements/builder.hpp>

namespace tyr::formalism::invariant
{

/// Drops atoms another atom covers and variables no atom uses (renumbering the rest), then sorts the atoms.
void normalize_invariant(urd::builder<Invariant, Repository>& inv);

}

#endif
