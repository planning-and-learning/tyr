// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_UNARY_OPERATOR_BUILDER_HPP_
#define TYR_FORMALISM_UNARY_OPERATOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/unary_operator_data.hpp"
#include "tyr/formalism/unary_operator_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>

namespace urd
{

/// The builder of UnaryOperator: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, ::tyr::formalism::ArithmeticOperatorKindOnly O, typename C>
struct builder<::tyr::formalism::UnaryOperator<T, O>, C>
{
    urd::key<::tyr::formalism::UnaryOperator<T, O>> index;
    O operation;
    std::variant<ygg::float_t,
                 urd::child<::tyr::formalism::UnaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::BinaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::MultiOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::FluentTag>, C>,
                 ::tyr::formalism::Duration>
        operand;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operation", &builder::operation>, urd::field<"operand", &builder::operand>> {}; }
};

}  // namespace urd

#endif
