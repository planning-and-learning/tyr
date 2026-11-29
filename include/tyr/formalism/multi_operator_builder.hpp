// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_MULTI_OPERATOR_BUILDER_HPP_
#define TYR_FORMALISM_MULTI_OPERATOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/multi_operator_data.hpp"
#include "tyr/formalism/multi_operator_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of MultiOperator: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, ::tyr::formalism::ArithmeticOperatorKindOnly O, typename C>
struct builder<::tyr::formalism::MultiOperator<T, O>, C>
{
    urd::key<::tyr::formalism::MultiOperator<T, O>> index;
    urd::built_t<O, C> operation = O::Add;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> operands;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operation", &builder::operation>, urd::field<"operands", &builder::operands>> {}; }
};

}  // namespace urd

#endif
