// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/metric_data.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <concepts>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::tests::planning_metric
{

using MetricIndex = urd::index<tyr::formalism::Metric>;
using MetricData = urd::data<tyr::formalism::Metric>;
using MetricView = urd::index_view<tyr::formalism::Metric, tyr::formalism::Repository>;

static_assert(std::constructible_from<MetricIndex, ygg::uint_t>);
static_assert(std::totally_ordered<MetricIndex>);
static_assert(std::totally_ordered<MetricData>);
static_assert(std::totally_ordered<MetricView>);
static_assert(std::same_as<MetricView, tyr::formalism::MetricView>);
static_assert(requires(MetricData& data) {
    data.index;
    data.optimization_direction;
    data.fexpr;
    { data == data } -> std::same_as<bool>;
});
static_assert(requires(const MetricView& view) {
    view.index();
    view.optimization_direction();
    view.fexpr();
    { view == view } -> std::same_as<bool>;
    { view < view } -> std::same_as<bool>;
});

static_assert(std::totally_ordered<tyr::formalism::OptimizationDirection>);
static_assert(tyr::formalism::OptimizationDirection::Minimize < tyr::formalism::OptimizationDirection::Maximize);
static_assert(tyr::formalism::to_string(tyr::formalism::OptimizationDirection::Minimize) == "minimize");

}  // namespace tyr::tests::planning_metric
