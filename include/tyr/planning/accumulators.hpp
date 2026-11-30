// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ACCUMULATORS_HPP_
#define TYR_PLANNING_ACCUMULATORS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/declarations.hpp"

#include <cstdint>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// What a plan has accumulated by a node, which a metric reads: total-cost (the actions' costs summed: their (increase
/// (total-cost) e) effects; one per transition in a task without a metric) and total-time (its makespan: the latest
/// earliest time of its happenings; 0 in a task without durative actions).
struct Accumulators
{
    ygg::float_t total_cost = 0;
    ygg::float_t total_time = 0;

    friend constexpr bool operator==(const Accumulators&, const Accumulators&) = default;

    static constexpr std::string_view name = "Accumulators";

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"total_cost", &Accumulators::total_cost>, urd::field<"total_time", &Accumulators::total_time>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// The accumulator a task's metric is where it is one alone: total-cost (also without a metric: its total-cost then
/// counts transitions), or total-time.
enum class MetricAccumulator : std::uint8_t
{
    TOTAL_COST,
    TOTAL_TIME,
};

/// Whether an auxiliary function (a metric's accumulator) is total-time; otherwise it is total-cost.
[[nodiscard]] inline bool is_total_time(std::string_view function_name) noexcept { return function_name == "total-time"; }

/// The direction a task's metric is optimized in: its metric's (minimize where it has none).
template<TaskKind Kind>
formalism::OptimizationDirection direction_of(const Task<Kind>& task);

/// The accumulators of a search's node whose path value is `g` (a search keeps one value per state): the metric's
/// accumulator `g` where the metric is one (total-cost, or total-time), total-cost `g` in a task without a metric; none
/// where the metric reads no accumulator (the searches reject the others).
template<TaskKind Kind>
Accumulators search_accumulators(const Task<Kind>& task, ygg::float_t g);

/// A metric's value as a cost to minimize: the value under minimize, its negation under maximize.
[[nodiscard]] inline ygg::float_t normalized_cost(formalism::OptimizationDirection direction, ygg::float_t metric) noexcept
{ return direction == formalism::OptimizationDirection::Maximize ? -metric : metric; }

}

#endif
