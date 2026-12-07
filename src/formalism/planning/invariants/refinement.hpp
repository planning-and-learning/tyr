// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INVARIANTS_REFINEMENT_HPP_
#define TYR_FORMALISM_PLANNING_INVARIANTS_REFINEMENT_HPP_

#include "proof.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/invariant_builder.hpp"
#include "utils.hpp"

#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::invariant
{

/// The candidates that extend `inv` by an atom a delete effect of the threat's action can balance its add with, each held
/// in `storage`.
urd::Store<urd::sequence<urd::builder<Invariant, Repository>>> refine_candidate(const urd::builder<Invariant, Repository>& inv,
                                                                                const Threat& threat,
                                                                                const urd::Store<urd::sequence<ActionVariantView<LiftedTag>>>& ops,
                                                                                CandidateStorage& storage);

/// One candidate per predicate and position of its counted variable (or none), each held in `storage`.
urd::Store<urd::sequence<urd::builder<Invariant, Repository>>> make_initial_candidates(PredicateListView<FluentTag> predicates, CandidateStorage& storage);

}

#endif
