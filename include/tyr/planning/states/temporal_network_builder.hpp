// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TEMPORAL_NETWORK_BUILDER_HPP_
#define TYR_PLANNING_STATES_TEMPORAL_NETWORK_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/temporal_network_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/semantics/canonicalization.hpp>

namespace urd
{

/// A temporal network being built (temporal_network_data.hpp): kept closed under each new constraint, so that
/// consistency, the earliest and latest time of a timepoint and the projection onto a subset of timepoints are reads.
template<typename C>
struct builder<::tyr::planning::TemporalNetwork, C>
{
    using Bound = ::tyr::formalism::Bound;
    using Timepoint = ::tyr::planning::Timepoint;
    static constexpr ygg::float_t epsilon = ::tyr::planning::temporal_epsilon;
    static constexpr ygg::float_t infinity = ::tyr::formalism::infinity;
    static constexpr ::tyr::formalism::Bound unbounded = ::tyr::formalism::unbounded;

    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    /// Its timepoints' number, and the tightest bound on each difference of two of them, row by row (the origin first).
    std::uint32_t timepoints;
    urd::built_t<urd::flat_vector<::tyr::formalism::Bound>, C> bounds;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// The network of the origin alone.
    builder() { clear(); }

    /// Back to the origin alone; buffers kept.
    void clear()
    {
        timepoints = 1;
        bounds.assign(1, ::tyr::formalism::Bound { 0, false });
    }

    [[nodiscard]] std::size_t size() const noexcept { return timepoints; }

    /// The tightest bound on t_j - t_i.
    [[nodiscard]] ::tyr::formalism::Bound distance(Timepoint i, Timepoint j) const noexcept { return at(i.value, j.value); }

    /// The earliest time of t_i (its lower bound relative to the origin: t_i >= value, or > value where strict).
    [[nodiscard]] ::tyr::formalism::Bound earliest(Timepoint i) const noexcept
    {
        const auto back = distance(i, Timepoint(0));
        return ::tyr::formalism::Bound { -back.value, back.strict };
    }

    /// The latest time of t_i (t_i <= value, or < value where strict; infinity: unbounded).
    [[nodiscard]] ::tyr::formalism::Bound latest(Timepoint i) const noexcept { return distance(Timepoint(0), i); }

    /// The time a schedule gives t_i at its earliest: earliest(i), epsilon later where that bound is strict (so it lies
    /// inside the open interval).
    [[nodiscard]] ygg::float_t earliest_time(Timepoint i) const noexcept
    {
        const auto bound = earliest(i);
        return bound.strict ? bound.value + epsilon : bound.value;
    }

    /// The makespan of its earliest schedule: the latest earliest time of a timepoint (0 for the origin alone).
    [[nodiscard]] ygg::float_t makespan() const noexcept
    {
        auto latest_time = ygg::float_t { 0 };
        for (std::uint32_t t = 0; t < timepoints; ++t)
            latest_time = std::max(latest_time, earliest_time(Timepoint(t)));
        return latest_time;
    }

    /// Whether `times` (one per timepoint) meets every bound t_j - t_i of the network, as it decides a bound: within its
    /// tolerance, a strict one excluding its value.
    [[nodiscard]] bool admits(std::span<const ygg::float_t> times) const
    {
        for (std::size_t i = 0; i < timepoints; ++i)
            for (std::size_t j = 0; j < timepoints; ++j)
            {
                const auto bound = at(i, j);
                if (i == j || bound.value == infinity)
                    continue;
                const auto difference = times[j] - times[i];
                const auto slack = ygg::FloatTolerance<ygg::float_t>::tolerance(bound.value, 0);
                const auto meets = bound.strict ? difference < bound.value + slack : difference <= bound.value + slack;
                if (!meets)
                    return false;
            }
        return true;
    }

    /// A new timepoint, unconstrained but not before the origin (time never runs backwards).
    Timepoint add_timepoint()
    {
        const auto old_size = timepoints;
        const auto new_size = timepoints + 1;
        bounds.resize(new_size * new_size, unbounded);
        // In place: each row moves to its wider place, the last first (a cell's new position is at or after its old one,
        // and after every cell still to move).
        for (std::size_t i = old_size; i-- > 0;)
            for (std::size_t j = old_size; j-- > 0;)
                bounds[(i * new_size) + j] = bounds[(i * old_size) + j];
        for (std::size_t k = 0; k < new_size; ++k)
        {
            bounds[(old_size * new_size) + k] = unbounded;
            bounds[(k * new_size) + old_size] = unbounded;
        }
        bounds[(old_size * new_size) + old_size] = ::tyr::formalism::Bound { 0, false };
        timepoints = static_cast<std::uint32_t>(new_size);
        // t_new >= t_0: t_0 - t_new <= 0. A fresh timepoint keeps the network consistent.
        static_cast<void>(constrain(Timepoint(old_size), Timepoint(0), ::tyr::formalism::Bound { 0, false }));
        return Timepoint(old_size);
    }

    /// Adds t_j - t_i <= bound (< where strict) and closes the network again (O(n^2)); false, with the network unchanged,
    /// if that is inconsistent: a cycle of negative value, or of value 0 with a strict edge.
    [[nodiscard]] bool constrain(Timepoint from, Timepoint to, ::tyr::formalism::Bound bound)
    {
        const auto i = std::size_t { from.value };
        const auto j = std::size_t { to.value };
        if (!::tyr::formalism::Bound::tighter(bound, at(i, j)))
            return true;
        // A cycle through the new edge: t_i - t_j <= d(j, i) and t_j - t_i <= bound.
        const auto cycle = at(j, i) + bound;
        if (cycle.value < -tolerance(bound.value) || (cycle.strict && cycle.value <= tolerance(bound.value)))
            return false;
        for (std::size_t a = 0; a < timepoints; ++a)
        {
            const auto to_i = at(a, i);
            if (to_i.value == infinity)
                continue;
            for (std::size_t b = 0; b < timepoints; ++b)
            {
                const auto from_j = at(j, b);
                if (from_j.value == infinity)
                    continue;
                const auto through = to_i + bound + from_j;
                if (::tyr::formalism::Bound::tighter(through, at(a, b)))
                    bounds[rank(a, b)] = through;
            }
        }
        return true;
    }

    /// Requires lower <= t_j - t_i <= upper (each < where strict; either may be infinite); false, with the network
    /// possibly tightened by the first bound, if inconsistent: callers drop the network then.
    [[nodiscard]] bool constrain_between(Timepoint i, Timepoint j, ::tyr::formalism::Bound lower, ::tyr::formalism::Bound upper)
    { return constrain(i, j, upper) && (lower.value == -infinity || constrain(j, i, ::tyr::formalism::Bound { -lower.value, lower.strict })); }

    /// Calls `each(from, to, bound)` for each finite bound between two of its timepoints: t_to - t_from <= bound (<
    /// where strict).
    template<typename Each>
    void for_each_bound(Each each) const
    {
        for (std::uint32_t i = 0; i < timepoints; ++i)
            for (std::uint32_t j = 0; j < timepoints; ++j)
                if (i != j && at(i, j).value != ::tyr::formalism::infinity)
                    each(Timepoint(i), Timepoint(j), at(i, j));
    }

    /// Constrains it by every finite bound of `other`, the timepoint t of `other` its `timepoint_of[t]`: false if that is
    /// inconsistent (then the bounds that kept it consistent are added).
    [[nodiscard]] bool include(const builder& other, std::span<const Timepoint> timepoint_of)
    {
        auto consistent = true;
        other.for_each_bound(
            [&](Timepoint from, Timepoint to, ::tyr::formalism::Bound bound)
            {
                if (!constrain(timepoint_of[from.value], timepoint_of[to.value], bound))
                    consistent = false;
            });
        return consistent;
    }

    /// A network's bounds, row by row: what it holds, and what a projection is written into.
    using Bounds = urd::built_t<urd::flat_vector<::tyr::formalism::Bound>, C>;

    /// Keeps only the timepoints `kept` (the origin first), in that order: the minimal network restricted to them, which
    /// implies exactly what the full one implies about them. Written into `projected` (the caller's, pooled), which it
    /// then takes: the caller gets the old bounds back, their capacity kept.
    void project(std::span<const Timepoint> kept, Bounds& projected)
    {
        const auto new_size = kept.size();
        projected.resize(new_size * new_size);
        for (std::size_t a = 0; a < new_size; ++a)
            for (std::size_t b = 0; b < new_size; ++b)
                projected[(a * new_size) + b] = distance(kept[a], kept[b]);
        bounds.swap(projected);
        timepoints = static_cast<std::uint32_t>(new_size);
    }

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"timepoints", &builder::timepoints>, urd::field<"bounds", &builder::bounds>> {}; }

private:
    /// The position of the bound on t_b - t_a in its bounds (row by row).
    [[nodiscard]] std::size_t rank(std::size_t a, std::size_t b) const noexcept { return (a * timepoints) + b; }

    /// The bound on t_b - t_a by the timepoints' positions (what the closure loops over).
    [[nodiscard]] ::tyr::formalism::Bound at(std::size_t a, std::size_t b) const noexcept { return bounds[rank(a, b)]; }

    static ygg::float_t tolerance(ygg::float_t bound) noexcept { return ygg::FloatTolerance<ygg::float_t>::tolerance(bound, 0); }
};

}  // namespace urd

#endif
