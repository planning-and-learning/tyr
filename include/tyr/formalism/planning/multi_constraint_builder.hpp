// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_MULTI_CONSTRAINT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_MULTI_CONSTRAINT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/multi_constraint_data.hpp"
#include "tyr/formalism/planning/multi_constraint_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of MultiConstraint: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, ::tyr::formalism::MultiConstraintOperator O, typename C>
struct builder<::tyr::formalism::MultiConstraint<T, O>, C>
{
    urd::key<::tyr::formalism::MultiConstraint<T, O>> index;
    urd::built_t<urd::flat_vector<::tyr::formalism::Constraint<T>>, C> operands;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operands", &builder::operands>> {}; }
};

}  // namespace urd

#endif
