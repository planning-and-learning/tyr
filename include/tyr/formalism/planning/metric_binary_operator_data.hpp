// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_BINARY_OPERATOR_DATA_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_BINARY_OPERATOR_DATA_HPP_

#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::MetricBinaryOperator>
{
    urd::key<::tyr::formalism::MetricBinaryOperator> index;
    ::tyr::formalism::ArithmeticOperatorKind operation = ::tyr::formalism::ArithmeticOperatorKind::Sub;
    ::tyr::formalism::MetricExpression left_operand;
    ::tyr::formalism::MetricExpression right_operand;

    data() = default;

    data(::tyr::formalism::ArithmeticOperatorKind operation_,
         ::tyr::formalism::MetricExpression left_operand_,
         ::tyr::formalism::MetricExpression right_operand_) :
        index(),
        operation(operation_),
        left_operand(std::move(left_operand_)),
        right_operand(std::move(right_operand_))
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

    [[nodiscard]] urd::key<::tyr::formalism::MetricBinaryOperator> key() const noexcept { return urd::key<::tyr::formalism::MetricBinaryOperator>(index); }
};

}

#endif
