// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_MULTI_OPERATOR_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_MULTI_OPERATOR_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/metric_multi_operator_data.hpp"
#include "tyr/formalism/planning/metric_multi_operator_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of MetricMultiOperator: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::MetricMultiOperator, C>
{
    urd::key<::tyr::formalism::MetricMultiOperator> index;
    ::tyr::formalism::ArithmeticOperatorKind operation {};
    urd::Store<urd::sequence<std::variant<ygg::float_t,
                                          urd::child<::tyr::formalism::MetricUnaryOperator, C>,
                                          urd::child<::tyr::formalism::MetricBinaryOperator, C>,
                                          urd::child<::tyr::formalism::MetricMultiOperator, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::TotalTimeTag>, C>>>>
        operands;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operation", &builder::operation>, urd::field<"operands", &builder::operands>> {}; }
};

}  // namespace urd

#endif
