// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_VIEW_HPP_

#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/metric_data.hpp"

#include <yggdrasil/core/config.hpp>
#include <fmt/base.h>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::Metric, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto optimization_direction() const noexcept { return self().template member<&urd::record_of<V>::optimization_direction>(); }

    auto fexpr() const noexcept { return self().template member<&urd::record_of<V>::fexpr>(); }
};
}  // namespace urd

/// A metric: (:metric minimize expression).
template<>
struct fmt::formatter<urd::index_view<tyr::formalism::Metric, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Metric, tyr::formalism::Repository>& value, fmt::format_context& context) const;
};

namespace tyr::formalism
{
/// A metric's value as a cost to minimize: the value under minimize, its negation under maximize.
[[nodiscard]] inline ygg::float_t normalized_cost(OptimizationDirection direction, ygg::float_t metric) noexcept
{ return direction == OptimizationDirection::Maximize ? -metric : metric; }
}

#endif
