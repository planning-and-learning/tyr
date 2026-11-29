// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_UNARY_OPERATOR_DATA_HPP_
#define TYR_FORMALISM_UNARY_OPERATOR_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <stdexcept>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

template<::tyr::TaskKind T, ::tyr::formalism::ArithmeticOperatorKindOnly O>
struct data<::tyr::formalism::UnaryOperator<T, O>>
{
    urd::key<::tyr::formalism::UnaryOperator<T, O>> index;
    O operation = O::Sub;
    ::tyr::formalism::FunctionExpression<T> operand;

    data() = default;

    data(O operation_, ::tyr::formalism::FunctionExpression<T> operand_) : index(), operation(operation_), operand(operand_)
    {
        if (!is_unary(operation))
            throw std::invalid_argument("unary operator must be Sub");
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operation", &data::operation>, urd::field<"operand", &data::operand>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::UnaryOperator<T, O>> key() const noexcept { return urd::key<::tyr::formalism::UnaryOperator<T, O>>(index); }
};

}

#endif
