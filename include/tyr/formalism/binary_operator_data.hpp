// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_BINARY_OPERATOR_DATA_HPP_
#define TYR_FORMALISM_BINARY_OPERATOR_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

template<::tyr::TaskKind T, ::tyr::formalism::OperatorKind O>
struct data<::tyr::formalism::BinaryOperator<T, O>>
{
    urd::key<::tyr::formalism::BinaryOperator<T, O>> index;
    O operation {};
    ::tyr::formalism::FunctionExpression<T> left_operand;
    ::tyr::formalism::FunctionExpression<T> right_operand;

    data() = default;

    data(O operation_, ::tyr::formalism::FunctionExpression<T> left_operand_, ::tyr::formalism::FunctionExpression<T> right_operand_) :
        index(),
        operation(operation_),
        left_operand(left_operand_),
        right_operand(right_operand_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"operation", &data::operation>,
                           urd::field<"left_operand", &data::left_operand>,
                           urd::field<"right_operand", &data::right_operand>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::BinaryOperator<T, O>> key() const noexcept { return urd::key<::tyr::formalism::BinaryOperator<T, O>>(index); }
};

}

#endif
