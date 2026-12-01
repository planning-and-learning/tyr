// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_MULTI_CONSTRAINT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_MULTI_CONSTRAINT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A connective of formulas over the state trajectory (and, or) over its operands.
template<::tyr::TaskKind T, ::tyr::formalism::MultiConstraintOperator O>
struct data<::tyr::formalism::MultiConstraint<T, O>>
{
    urd::key<::tyr::formalism::MultiConstraint<T, O>> index;
    urd::flat_vector<::tyr::formalism::Constraint<T>> operands;

    data() = default;

    explicit data(urd::flat_vector<::tyr::formalism::Constraint<T>> operands_) : index(), operands(std::move(operands_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operands", &data::operands>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::MultiConstraint<T, O>> key() const noexcept { return urd::key<::tyr::formalism::MultiConstraint<T, O>>(index); }
};

}  // namespace urd

#endif
