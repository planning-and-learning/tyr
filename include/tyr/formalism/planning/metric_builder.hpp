// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/metric_data.hpp"
#include "tyr/formalism/planning/metric_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of Metric: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::Metric, C>
{
    urd::key<::tyr::formalism::Metric> index;
    urd::built_t<::tyr::formalism::OptimizationDirection, C> optimization_direction = ::tyr::formalism::OptimizationDirection::Minimize;
    urd::built_t<::tyr::formalism::FunctionExpression<::tyr::GroundTag>, C> fexpr;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"optimization_direction", &builder::optimization_direction>, urd::field<"fexpr", &builder::fexpr>> {}; }
};

}  // namespace urd

#endif
