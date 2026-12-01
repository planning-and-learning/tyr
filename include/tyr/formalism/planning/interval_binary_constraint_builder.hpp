// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INTERVAL_BINARY_CONSTRAINT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_INTERVAL_BINARY_CONSTRAINT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_data.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of IntervalBinaryConstraint: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, ::tyr::formalism::IntervalBinaryConstraintOperator O, typename C>
struct builder<::tyr::formalism::IntervalBinaryConstraint<T, O>, C>
{
    urd::key<::tyr::formalism::IntervalBinaryConstraint<T, O>> index;
    urd::built_t<ygg::float_t, C> lower;
    urd::built_t<ygg::float_t, C> upper;
    urd::built_t<::tyr::formalism::Constraint<T>, C> left_operand;
    urd::built_t<::tyr::formalism::Constraint<T>, C> right_operand;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"lower", &builder::lower>,
                           urd::field<"upper", &builder::upper>,
                           urd::field<"left_operand", &builder::left_operand>,
                           urd::field<"right_operand", &builder::right_operand>> {};
    }
};

}  // namespace urd

#endif
