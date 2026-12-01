// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INTERVAL_CONSTRAINT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_INTERVAL_CONSTRAINT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A modal operator over one formula over the state trajectory and an interval of time (hold-during, once, historically):
/// lower and upper (infinity: unbounded; once and historically untimed over [0, infinity]).
template<::tyr::TaskKind T, ::tyr::formalism::IntervalConstraintOperator O>
struct data<::tyr::formalism::IntervalConstraint<T, O>>
{
    urd::key<::tyr::formalism::IntervalConstraint<T, O>> index;
    ygg::float_t lower = 0;
    ygg::float_t upper = 0;
    ::tyr::formalism::Constraint<T> operand;

    data() = default;

    data(ygg::float_t lower_, ygg::float_t upper_, ::tyr::formalism::Constraint<T> operand_) : index(), lower(lower_), upper(upper_), operand(std::move(operand_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"lower", &data::lower>, urd::field<"upper", &data::upper>, urd::field<"operand", &data::operand>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::IntervalConstraint<T, O>> key() const noexcept { return urd::key<::tyr::formalism::IntervalConstraint<T, O>>(index); }
};

}  // namespace urd

#endif
