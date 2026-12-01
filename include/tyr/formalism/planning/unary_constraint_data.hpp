// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_UNARY_CONSTRAINT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_UNARY_CONSTRAINT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A modal operator over one formula over the state trajectory (not, at end, always, sometime, at-most-once, next, weak-next,
/// yesterday, weak-yesterday).
template<::tyr::TaskKind T, ::tyr::formalism::UnaryConstraintOperator O>
struct data<::tyr::formalism::UnaryConstraint<T, O>>
{
    urd::key<::tyr::formalism::UnaryConstraint<T, O>> index;
    ::tyr::formalism::Constraint<T> operand;

    data() = default;

    explicit data(::tyr::formalism::Constraint<T> operand_) : index(), operand(std::move(operand_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operand", &data::operand>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::UnaryConstraint<T, O>> key() const noexcept { return urd::key<::tyr::formalism::UnaryConstraint<T, O>>(index); }
};

}  // namespace urd

#endif
