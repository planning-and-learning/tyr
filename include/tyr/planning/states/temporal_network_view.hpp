// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TEMPORAL_NETWORK_VIEW_HPP_
#define TYR_PLANNING_STATES_TEMPORAL_NETWORK_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/temporal_network_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <algorithm>
#include <cstddef>
#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>

/// A temporal network read (a stored timeline's, or a builder's): its bounds and its earliest schedule.
template<typename V>
struct urd::view_mixin<::tyr::planning::TemporalNetwork, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

    /// The position of the bound on t_b - t_a in its bounds (row by row).
    [[nodiscard]] std::size_t rank(std::size_t a, std::size_t b) const noexcept { return (a * size()) + b; }

    /// The bound on t_b - t_a by the timepoints' positions.
    [[nodiscard]] ::tyr::planning::TemporalBound at(std::size_t a, std::size_t b) const noexcept
    { return bounds()[rank(a, b)]; }

public:
    [[nodiscard]] std::size_t size() const noexcept { return self().template member<&urd::record_of<V>::timepoints>(); }

    [[nodiscard]] decltype(auto) bounds() const noexcept { return self().template member<&urd::record_of<V>::bounds>(); }

    /// The tightest bound on t_j - t_i.
    [[nodiscard]] ::tyr::planning::TemporalBound distance(::tyr::planning::Timepoint i, ::tyr::planning::Timepoint j) const noexcept
    { return at(i.value, j.value); }

    /// The time its earliest schedule gives t_i (epsilon inside a strict lower bound).
    [[nodiscard]] ygg::float_t earliest_time(::tyr::planning::Timepoint i) const noexcept
    {
        const auto back = distance(i, ::tyr::planning::Timepoint(0));
        return back.strict ? -back.value + ::tyr::planning::temporal_epsilon : -back.value;
    }

    /// The makespan of its earliest schedule (0 for the origin alone).
    [[nodiscard]] ygg::float_t makespan() const noexcept
    {
        auto latest_time = ygg::float_t { 0 };
        for (std::uint32_t t = 0; t < size(); ++t)
            latest_time = std::max(latest_time, earliest_time(::tyr::planning::Timepoint(t)));
        return latest_time;
    }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"distance", &view_mixin::distance, urd::arg<"i">, urd::arg<"j">>,
                              urd::function<"earliest_time", &view_mixin::earliest_time, urd::arg<"i">>,
                              urd::function<"makespan", &view_mixin::makespan>> {};
    }
};

#endif
