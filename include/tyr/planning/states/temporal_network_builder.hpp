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
#include <urd/elements/canonical.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/pack.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A temporal network being built (temporal_network_data.hpp): kept closed under each new constraint, so that
/// consistency, the earliest and latest time of a timepoint and the projection onto a subset of timepoints are reads.
template<typename C>
struct builder<::tyr::planning::TemporalNetwork, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    /// Its timepoints' number, and the tightest bound on each difference of two of them, row by row (the origin first).
    std::uint32_t timepoints {};
    std::vector<::tyr::formalism::Bound> bounds;

    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// Back to the origin alone; buffers kept. A network is cleared before it is built (a pooled one is when it is
    /// checked out: urd::clear_fields).
    void clear()
    {
        timepoints = 1;
        bounds.assign(1, ::tyr::formalism::Bound { 0, false });
    }

    /// A new timepoint, unconstrained but not before the origin (time never runs backwards).
    ::tyr::planning::Timepoint add_timepoint()
    {
        const auto old_size = std::size_t { timepoints };
        const auto new_size = old_size + 1;
        bounds.resize(new_size * new_size, ::tyr::formalism::unbounded);
        // In place: each row moves to its wider place, the last first (a cell's new position is at or after its old one,
        // and after every cell still to move).
        for (std::size_t i = old_size; i-- > 0;)
            for (std::size_t j = old_size; j-- > 0;)
                bounds[(i * new_size) + j] = bounds[(i * old_size) + j];
        for (std::size_t k = 0; k < new_size; ++k)
        {
            bounds[(old_size * new_size) + k] = ::tyr::formalism::unbounded;
            bounds[(k * new_size) + old_size] = ::tyr::formalism::unbounded;
        }
        bounds[(old_size * new_size) + old_size] = ::tyr::formalism::Bound { 0, false };
        timepoints = static_cast<std::uint32_t>(new_size);
        // t_new >= t_0: t_0 - t_new <= 0. A fresh timepoint keeps the network consistent.
        const auto added = ::tyr::planning::Timepoint(static_cast<std::uint32_t>(old_size));
        static_cast<void>(constrain(added, ::tyr::planning::Timepoint(0), ::tyr::formalism::Bound { 0, false }));
        return added;
    }

    /// Adds t_j - t_i <= bound (< where strict) and closes the network again (O(n^2)); false, with the network unchanged,
    /// if that is inconsistent: a cycle of negative value, or of value 0 with a strict edge.
    [[nodiscard]] bool constrain(::tyr::planning::Timepoint i, ::tyr::planning::Timepoint j, ::tyr::formalism::Bound bound)
    {
        const auto row = std::size_t { i.value };
        const auto column = std::size_t { j.value };
        if (!::tyr::formalism::Bound::tighter(bound, at(row, column)))
            return true;
        // A cycle through the new edge: t_i - t_j <= d(j, i) and t_j - t_i <= bound.
        const auto cycle = at(column, row) + bound;
        const auto slack = ygg::FloatTolerance<ygg::float_t>::tolerance(bound.value, 0);
        if (cycle.value < -slack || (cycle.strict && cycle.value <= slack))
            return false;
        for (std::size_t a = 0; a < timepoints; ++a)
        {
            const auto to_i = at(a, row);
            if (to_i.value == ::tyr::formalism::infinity)
                continue;
            for (std::size_t b = 0; b < timepoints; ++b)
            {
                const auto from_j = at(column, b);
                if (from_j.value == ::tyr::formalism::infinity)
                    continue;
                const auto through = to_i + bound + from_j;
                if (::tyr::formalism::Bound::tighter(through, at(a, b)))
                    bounds[(a * timepoints) + b] = through;
            }
        }
        return true;
    }

    /// Requires lower <= t_j - t_i <= upper (each < where strict; either may be infinite); false, with the network
    /// possibly tightened by the first bound, if inconsistent: callers drop the network then.
    [[nodiscard]] bool
    constrain_between(::tyr::planning::Timepoint i, ::tyr::planning::Timepoint j, ::tyr::formalism::Bound lower, ::tyr::formalism::Bound upper)
    {
        return constrain(i, j, upper)
               && (lower.value == -::tyr::formalism::infinity || constrain(j, i, ::tyr::formalism::Bound { -lower.value, lower.strict }));
    }

    /// Constrains it by every finite bound of `other`, the timepoint t of `other` its `timepoint_of[t]`: false if that is
    /// inconsistent (then the bounds that kept it consistent are added).
    [[nodiscard]] bool include(const builder& other, std::span<const ::tyr::planning::Timepoint> timepoint_of)
    {
        auto consistent = true;
        for (std::size_t i = 0; i < other.timepoints; ++i)
            for (std::size_t j = 0; j < other.timepoints; ++j)
            {
                const auto bound = other.at(i, j);
                if (i != j && bound.value != ::tyr::formalism::infinity && !constrain(timepoint_of[i], timepoint_of[j], bound))
                    consistent = false;
            }
        return consistent;
    }

    /// Keeps only the timepoints `kept` (the origin first), in that order: the minimal network restricted to them, which
    /// implies exactly what the full one implies about them. Written into `projected` (the caller's, pooled), which it
    /// then takes: the caller gets the old bounds back, their capacity kept.
    void project(std::span<const ::tyr::planning::Timepoint> kept, std::vector<::tyr::formalism::Bound>& projected)
    {
        const auto new_size = kept.size();
        projected.resize(new_size * new_size);
        for (std::size_t a = 0; a < new_size; ++a)
            for (std::size_t b = 0; b < new_size; ++b)
                projected[(a * new_size) + b] = at(kept[a].value, kept[b].value);
        bounds.swap(projected);
        timepoints = static_cast<std::uint32_t>(new_size);
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"timepoints", &builder::timepoints>, urd::field<"bounds", &builder::bounds>> {}; }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<
            urd::function<"clear", &builder::clear>,
            urd::function<"add_timepoint", &builder::add_timepoint>,
            urd::function<"constrain", &builder::constrain, urd::arg<"i">, urd::arg<"j">, urd::arg<"bound">>,
            urd::function<"constrain_between", &builder::constrain_between, urd::arg<"i">, urd::arg<"j">, urd::arg<"lower">, urd::arg<"upper">>,
            urd::function<"include", &builder::include, urd::arg<"other">, urd::arg<"timepoint_of">>,
            urd::function<"project", &builder::project, urd::arg<"kept">, urd::arg<"projected">>> {};
    }

private:
    /// The bound on t_b - t_a by the timepoints' positions (row by row).
    [[nodiscard]] ::tyr::formalism::Bound at(std::size_t a, std::size_t b) const noexcept { return bounds[(a * timepoints) + b]; }
};

}  // namespace urd

#endif
