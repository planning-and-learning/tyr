// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_INSERT_ROW_HPP_
#define TYR_FORMALISM_INSERT_ROW_HPP_

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <ranges>
#include <stdexcept>
#include <urd/elements/copy.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::formalism
{

/// The row of the relation, which `repository` sees, with one value per argument.
template<typename T, std::ranges::input_range Values>
ygg::RowView<T, Repository> insert_row(urd::index_view<T, Repository> relation, const Values& values, Repository& repository, Builder& builder)
{
    auto row = checkout<ygg::Row<T>>(builder);
    row->relation = relation;
    for (const auto value : values)
        row->values.push_back(value);
    if (row->values.size() != relation.arity())
        throw std::invalid_argument("insert_row(...): the number of values does not match the relation's arity.");
    return repository.insert(*row, builder).first;
}

/// The ground atom of a predicate's row in `repository`, which gets a copy of the row unless it sees it.
template<FactKind F>
AtomView<GroundTag, F> insert_ground(PredicateRowView<F> row, Repository& repository, Builder& builder)
{
    auto atom = checkout<Atom<GroundTag, F>>(builder);
    atom->row = urd::copy(row, repository, builder);
    return repository.insert(*atom, builder).first;
}

/// Likewise the ground function term of a function's row.
template<FactKind F>
FunctionTermView<GroundTag, F> insert_ground(FunctionRowView<F> row, Repository& repository, Builder& builder)
{
    auto fterm = checkout<FunctionTerm<GroundTag, F>>(builder);
    fterm->row = urd::copy(row, repository, builder);
    return repository.insert(*fterm, builder).first;
}

}

#endif
