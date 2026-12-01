// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_BINARY_OPERATOR_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_BINARY_OPERATOR_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/metric_binary_operator_data.hpp"
#include "tyr/formalism/planning/metric_binary_operator_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of MetricBinaryOperator: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::MetricBinaryOperator, C>
{
    urd::key<::tyr::formalism::MetricBinaryOperator> index;
    urd::built_t<::tyr::formalism::ArithmeticOperatorKind, C> operation = ::tyr::formalism::ArithmeticOperatorKind::Sub;
    urd::built_t<::tyr::formalism::MetricExpression, C> left_operand;
    urd::built_t<::tyr::formalism::MetricExpression, C> right_operand;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operation", &builder::operation>, urd::field<"left_operand", &builder::left_operand>, urd::field<"right_operand", &builder::right_operand>> {}; }
};

}  // namespace urd

#endif
