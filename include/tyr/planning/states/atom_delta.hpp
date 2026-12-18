// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_ATOM_DELTA_HPP_
#define TYR_PLANNING_STATES_ATOM_DELTA_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"

#include <stdexcept>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// The ground atoms that differ between two states of a task, any two (not only a parent and its successor, as
/// StateDelta): fluent and derived atoms true in `after` only (added) or in `before` only (removed). Static atoms are
/// the same in every state of a task.
struct AtomDelta
{
    struct Atoms
    {
        urd::Store<urd::sequence<formalism::AtomView<GroundTag, formalism::FluentTag>>> fluent_atoms;
        urd::Store<urd::sequence<formalism::AtomView<GroundTag, formalism::DerivedTag>>> derived_atoms;

        void clear() noexcept
        {
            fluent_atoms.clear();
            derived_atoms.clear();
        }
    };

    Atoms added;
    Atoms removed;

    void clear() noexcept
    {
        added.clear();
        removed.clear();
    }
};

/// Appends the atoms of kind F true in `lhs` but not in `rhs`.
template<formalism::FactKind F, TaskKind Kind, StateBuilderViewConcept<Kind> Lhs, StateBuilderViewConcept<Kind> Rhs>
void append_atoms_only_in(const Lhs& lhs, const Rhs& rhs, urd::Store<urd::sequence<formalism::AtomView<GroundTag, F>>>& atoms)
{
    for (const auto atom : lhs.template atoms<F>())
        if (!rhs.test(atom))
            atoms.push_back(atom);
}

/// The atoms added and removed from `before` to `after`, two states of one task, each of either form (registered or
/// being built). Linear in the states' atoms.
template<TaskKind Kind, StateBuilderViewConcept<Kind> Before, StateBuilderViewConcept<Kind> After>
void compute_atom_delta(const Before& before, const After& after, AtomDelta& out)
{
    if (before.context().task() != after.context().task())
        throw std::invalid_argument("compute_atom_delta: the states are of different tasks.");
    out.clear();
    append_atoms_only_in<formalism::FluentTag, Kind>(before, after, out.removed.fluent_atoms);
    append_atoms_only_in<formalism::FluentTag, Kind>(after, before, out.added.fluent_atoms);
    append_atoms_only_in<formalism::DerivedTag, Kind>(before, after, out.removed.derived_atoms);
    append_atoms_only_in<formalism::DerivedTag, Kind>(after, before, out.added.derived_atoms);
}

}  // namespace tyr::planning

#endif
