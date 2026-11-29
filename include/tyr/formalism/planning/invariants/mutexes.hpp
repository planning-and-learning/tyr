// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INVARIANTS_MUTEXES_HPP_
#define TYR_FORMALISM_PLANNING_INVARIANTS_MUTEXES_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"

#include <optional>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::invariant
{

/// Ground atoms of which at most one is true in every reachable state. `invariant` is the invariant the group
/// instantiates and `objects` the objects bound to its rigid variables, in variable order. A single atom outside any
/// usable instance has no invariant.
struct MutexGroup
{
    std::optional<InvariantView> invariant;
    ObjectViewList objects;
    AtomViewList<GroundTag, FluentTag> atoms;
};

/// Greedy cover: repeatedly takes the invariant instance with the most uncovered atoms. Only instances with exactly
/// one true initial atom are candidates. Each returned group becomes one FDR variable.
urd::Store<urd::sequence<MutexGroup>> compute_mutex_groups(const AtomViewList<GroundTag, FluentTag>& initial_atoms,
                                                           const AtomViewList<GroundTag, FluentTag>& all_atoms,
                                                           const InvariantViewList& invariants);

/// Cover in a fixed invariant order: every atom joins the first invariant in the order that contains it, and atoms of
/// no listed invariant stay single. An instance with more than one true initial atom violates its invariant; its
/// atoms stay single. So the variable structure is determined by the order rather than by the task.
urd::Store<urd::sequence<MutexGroup>> compute_mutex_groups_in_order(const AtomViewList<GroundTag, FluentTag>& initial_atoms,
                                                                    const AtomViewList<GroundTag, FluentTag>& all_atoms,
                                                                    const InvariantViewList& invariant_order);

/// Every instance of the invariants with at least two reachable atoms and at most one true initial atom: all mutex groups
/// the invariants prove for the task, overlapping in general. Deterministic order.
urd::Store<urd::sequence<MutexGroup>> compute_all_mutex_groups(const AtomViewList<GroundTag, FluentTag>& initial_atoms,
                                                               const AtomViewList<GroundTag, FluentTag>& all_atoms,
                                                               const InvariantViewList& invariants);
}

#endif
