// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_BINARY_OPERATOR_BUILDER_HPP_
#define TYR_FORMALISM_BINARY_OPERATOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_data.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>

namespace urd
{

/// The builder of BinaryOperator: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, ::tyr::formalism::OperatorKind O, typename C>
struct builder<::tyr::formalism::BinaryOperator<T, O>, C>
{
    urd::key<::tyr::formalism::BinaryOperator<T, O>> index;
    O operation;
    std::variant<ygg::float_t,
                 urd::child<::tyr::formalism::UnaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::BinaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::MultiOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::FluentTag>, C>,
                 ::tyr::formalism::Duration>
        left_operand;
    std::variant<ygg::float_t,
                 urd::child<::tyr::formalism::UnaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::BinaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::MultiOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::FluentTag>, C>,
                 ::tyr::formalism::Duration>
        right_operand;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"operation", &builder::operation>,
                           urd::field<"left_operand", &builder::left_operand>,
                           urd::field<"right_operand", &builder::right_operand>> {};
    }
};

}  // namespace urd

#endif
