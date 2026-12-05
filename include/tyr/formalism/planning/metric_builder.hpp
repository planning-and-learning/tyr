// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/metric_data.hpp"
#include "tyr/formalism/planning/metric_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>

namespace urd
{

/// The builder of Metric: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::Metric, C>
{
    urd::key<::tyr::formalism::Metric> index;
    ::tyr::formalism::OptimizationDirection optimization_direction {};
    std::variant<ygg::float_t,
                 urd::child<::tyr::formalism::MetricUnaryOperator, C>,
                 urd::child<::tyr::formalism::MetricBinaryOperator, C>,
                 urd::child<::tyr::formalism::MetricMultiOperator, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::TotalTimeTag>, C>>
        fexpr;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"optimization_direction", &builder::optimization_direction>, urd::field<"fexpr", &builder::fexpr>> {}; }
};

}  // namespace urd

#endif
