// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_PROGRAMS_ROW_TO_ATOM_HPP_
#define TYR_PLANNING_PROGRAMS_ROW_TO_ATOM_HPP_

#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/insert_row.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/planning/task_view.hpp"

#include <cassert>

namespace tyr::planning
{

/// The mapping from the derived rows of a program to the task's atoms: a program names a fact by its predicate and row, a
/// state by its atom. `repository` is the task's.
template<TaskKind Kind>
class RowToAtom;

/// A lifted program's rows are new in every evaluation, and their atoms may be too: each is interned.
template<>
class RowToAtom<LiftedTag>
{
public:
    explicit RowToAtom(const formalism::PlanningTask<LiftedTag>& /*task*/) {}

    [[nodiscard]] auto operator()(formalism::PredicateRowView<formalism::DerivedTag> row, formalism::Repository& repository, formalism::Builder& builder) const
    { return formalism::insert_ground(row, repository, builder).index(); }
};

/// A ground program's rows are the task's, whose atoms are all known.
template<>
class RowToAtom<GroundTag>
{
public:
    explicit RowToAtom(const formalism::PlanningTask<GroundTag>& task)
    {
        for (const auto atom : task.atoms(formalism::DerivedTag {}))
            m_atoms.insert_or_assign(atom.row().index(), atom.index());
    }

    [[nodiscard]] auto operator()(formalism::PredicateRowView<formalism::DerivedTag> row, formalism::Repository&, formalism::Builder&) const
    {
        const auto* atom = m_atoms.find(row.index());
        assert(atom && "The axioms derive only atoms of the ground task.");
        return *atom;
    }

private:
    datalog::DenseRelationMap<formalism::PredicateTag, formalism::DerivedTag, urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>> m_atoms;
};

}

#endif
