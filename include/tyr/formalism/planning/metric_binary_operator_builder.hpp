// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_BINARY_OPERATOR_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_BINARY_OPERATOR_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/metric_binary_operator_data.hpp"
#include "tyr/formalism/planning/metric_binary_operator_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>

namespace urd
{

/// The builder of MetricBinaryOperator: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::MetricBinaryOperator, C>
{
    urd::key<::tyr::formalism::MetricBinaryOperator> index;
    ::tyr::formalism::ArithmeticOperatorKind operation {};
    std::variant<ygg::float_t,
                 urd::child<::tyr::formalism::MetricUnaryOperator, C>,
                 urd::child<::tyr::formalism::MetricBinaryOperator, C>,
                 urd::child<::tyr::formalism::MetricMultiOperator, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::TotalTimeTag>, C>>
        left_operand;
    std::variant<ygg::float_t,
                 urd::child<::tyr::formalism::MetricUnaryOperator, C>,
                 urd::child<::tyr::formalism::MetricBinaryOperator, C>,
                 urd::child<::tyr::formalism::MetricMultiOperator, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::TotalTimeTag>, C>>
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
