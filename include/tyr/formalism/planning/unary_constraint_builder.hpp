// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_UNARY_CONSTRAINT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_UNARY_CONSTRAINT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/unary_constraint_data.hpp"
#include "tyr/formalism/planning/unary_constraint_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of UnaryConstraint: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, ::tyr::formalism::UnaryConstraintOperator O, typename C>
struct builder<::tyr::formalism::UnaryConstraint<T, O>, C>
{
    urd::key<::tyr::formalism::UnaryConstraint<T, O>> index;
    urd::built_t<::tyr::formalism::Constraint<T>, C> operand;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operand", &builder::operand>> {}; }
};

}  // namespace urd

#endif
