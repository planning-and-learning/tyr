// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TEMPORAL_NETWORK_VIEW_HPP_
#define TYR_PLANNING_STATES_TEMPORAL_NETWORK_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/temporal_network_data.hpp"
#include "tyr/planning/states/temporal_network_row_view.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>

/// A temporal network read (a stored timeline's, or a builder's): its bounds and its earliest schedule.
template<typename V>
struct urd::view_mixin<::tyr::planning::TemporalNetwork, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) rows() const noexcept { return self().template member<&urd::record_of<V>::rows>(); }

    [[nodiscard]] std::uint32_t timepoints() const noexcept { return static_cast<std::uint32_t>(rows().size()); }

    /// The tightest bound on t_j - t_i: the bound t_i's row holds into t_j, where it holds one; else implied (a stored
    /// row holds only its bounds into the anchors): 0 to itself, unbounded into any other timepoint.
    [[nodiscard]] ::tyr::formalism::Bound distance(::tyr::planning::Timepoint i, ::tyr::planning::Timepoint j) const noexcept
    {
        const auto& bounds = rows()[i.value].bounds();
        if (j.value < bounds.size())
            return bounds[j.value];
        return i == j ? ::tyr::formalism::Bound { 0, false } : ::tyr::formalism::unbounded;
    }

    /// The earliest time of t_i (its lower bound relative to the origin: t_i >= value, or > value where strict).
    [[nodiscard]] ::tyr::formalism::Bound earliest(::tyr::planning::Timepoint i) const noexcept
    {
        const auto back = distance(i, ::tyr::planning::Timepoint(0));
        return ::tyr::formalism::Bound { -back.value, back.strict };
    }

    /// The latest time of t_i (t_i <= value, or < value where strict; infinity: unbounded).
    [[nodiscard]] ::tyr::formalism::Bound latest(::tyr::planning::Timepoint i) const noexcept { return distance(::tyr::planning::Timepoint(0), i); }

    /// The time a schedule gives t_i at its earliest: earliest(i), epsilon later where that bound is strict (so it lies
    /// inside the open interval).
    [[nodiscard]] ygg::float_t earliest_time(::tyr::planning::Timepoint i) const noexcept
    {
        const auto bound = earliest(i);
        return bound.strict ? bound.value + ::tyr::planning::temporal_epsilon : bound.value;
    }

    /// The makespan of its earliest schedule: the latest earliest time of a timepoint (0 for the origin alone).
    [[nodiscard]] ygg::float_t makespan() const noexcept
    {
        auto latest_time = ygg::float_t { 0 };
        for (std::uint32_t t = 0; t < timepoints(); ++t)
            latest_time = std::max(latest_time, earliest_time(::tyr::planning::Timepoint(t)));
        return latest_time;
    }

    /// Whether `times` (one per timepoint) meets every bound t_j - t_i of the network, as it decides a bound: within its
    /// tolerance, a strict one excluding its value.
    [[nodiscard]] bool admits(std::span<const ygg::float_t> times) const
    {
        for (std::uint32_t i = 0; i < timepoints(); ++i)
            for (std::uint32_t j = 0; j < timepoints(); ++j)
            {
                const auto bound = distance(::tyr::planning::Timepoint(i), ::tyr::planning::Timepoint(j));
                if (i == j || bound.value == ::tyr::formalism::infinity)
                    continue;
                const auto difference = times[j] - times[i];
                // Relative to the largest operand (either time or the bound): rounding grows with it.
                const auto slack = ygg::FloatTolerance<ygg::float_t>::tolerance(std::max(std::abs(times[i]), std::abs(times[j])), bound.value);
                const auto meets = bound.strict ? difference < bound.value + slack : difference <= bound.value + slack;
                if (!meets)
                    return false;
            }
        return true;
    }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"timepoints", &view_mixin::timepoints>,
                              urd::function<"distance", &view_mixin::distance, urd::arg<"i">, urd::arg<"j">>,
                              urd::function<"earliest", &view_mixin::earliest, urd::arg<"i">>,
                              urd::function<"latest", &view_mixin::latest, urd::arg<"i">>,
                              urd::function<"earliest_time", &view_mixin::earliest_time, urd::arg<"i">>,
                              urd::function<"makespan", &view_mixin::makespan>,
                              urd::function<"admits", &view_mixin::admits, urd::arg<"times">>> {};
    }
};

#endif
