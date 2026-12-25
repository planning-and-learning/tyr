// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INVARIANTS_ORDERING_HPP_
#define TYR_FORMALISM_PLANNING_INVARIANTS_ORDERING_HPP_

#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"

#include <cstdint>
#include <urd/elements/concepts.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::invariant
{

/// Invariant orders for GroundTaskInstantiationOptions::invariant_order, computed from the invariants alone.
///
/// The order is built greedily. Taking an invariant takes its predicates: later invariants keep only their residual,
/// the atoms whose predicate no earlier invariant took. A residual is informative when it has more than one atom or one
/// atom with a counted variable. Every invariant is in the order: the informative ones come first, and once no
/// remaining invariant is informative, the others follow, because the ground atoms that earlier groups leave uncovered
/// can still form non-trivial mutex groups. At each step the criteria narrow the remaining invariants in turn, in any
/// composition; of those left, the first in the input is taken.

enum class InvariantOrderCriterion : std::uint8_t
{
    /// Keep the invariants that take the fewest predicates from the others: residual predicates that another
    /// remaining invariant's residual also contains.
    MinStolenPredicates,
    /// Keep the invariants whose residual has the most atoms: more atom forms in one variable, counted without
    /// assumptions about the number of objects.
    MaxResidualAtoms,
    /// Keep the invariants whose fmt text (to_string) is smallest.
    Lexicographic,
    /// Keep one invariant drawn uniformly at random with InvariantOrderOptions::random_seed.
    Random,
};

struct InvariantOrderOptions
{
    /// Applied in this order at each greedy step.
    urd::Store<urd::sequence<InvariantOrderCriterion>> criteria = { InvariantOrderCriterion::MinStolenPredicates,
                                                                    InvariantOrderCriterion::MaxResidualAtoms,
                                                                    InvariantOrderCriterion::Lexicographic };
    std::uint64_t random_seed = 0;

    using fields = urd::Fields<urd::field<"criteria", &InvariantOrderOptions::criteria>, urd::field<"random_seed", &InvariantOrderOptions::random_seed>>;
};

/// Repeatedly takes the invariant the criteria choose among those whose residual is informative, or among all remaining
/// ones once none is; returns every distinct invariant.
InvariantViewList compute_invariant_order_greedy(const InvariantViewList& invariants, const InvariantOrderOptions& options = {});

/// Throws std::invalid_argument unless `invariant_order` is a sequence of distinct invariants of `synthesized` (those
/// synthesized for the domain) interned into `domain_repository`.
void validate_invariant_order(const InvariantViewList& invariant_order, const InvariantViewList& synthesized, const Repository& domain_repository);

}

#endif
