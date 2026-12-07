// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_UNARY_OPERATOR_DATA_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_UNARY_OPERATOR_DATA_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"

#include <stdexcept>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::MetricUnaryOperator>
{
    urd::key<::tyr::formalism::MetricUnaryOperator> index;
    ::tyr::formalism::ArithmeticOperatorKind operation = ::tyr::formalism::ArithmeticOperatorKind::Sub;
    ::tyr::formalism::MetricExpression operand;

    data() = default;

    data(::tyr::formalism::ArithmeticOperatorKind operation_, ::tyr::formalism::MetricExpression operand_) :
        index(),
        operation(operation_),
        operand(std::move(operand_))
    {
        if (!::tyr::formalism::is_unary(operation))
            throw std::invalid_argument("a metric's unary operator must be Sub");
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operation", &data::operation>, urd::field<"operand", &data::operand>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::MetricUnaryOperator> key() const noexcept { return urd::key<::tyr::formalism::MetricUnaryOperator>(index); }
};

}

#endif
