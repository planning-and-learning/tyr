// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_TEMPORAL_NETWORK_HPP_
#define TYR_PLANNING_STATES_STORAGES_TEMPORAL_NETWORK_HPP_

#include <algorithm>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// A bound on a difference of timepoints: t_j - t_i <= value, or < value where it is strict (a duration constraint with <
/// or >). Bounds add as their values do, strict if either is; of two bounds with equal values the strict one is the
/// tighter. Compared (<=>) by value, then strictness: an order for canonical sorting, not tightness (tighter).
struct TemporalBound
{
    ygg::float_t value = 0;
    bool strict = false;

    friend constexpr TemporalBound operator+(TemporalBound lhs, TemporalBound rhs) noexcept
    { return TemporalBound { lhs.value + rhs.value, lhs.strict || rhs.strict }; }

    friend constexpr bool operator==(const TemporalBound&, const TemporalBound&) = default;
    friend constexpr auto operator<=>(const TemporalBound&, const TemporalBound&) = default;

    /// Whether `lhs`, as an upper bound, is tighter than `rhs`: a smaller value, or the same value, strict where `rhs` is
    /// not.
    [[nodiscard]] static constexpr bool tighter(TemporalBound lhs, TemporalBound rhs) noexcept
    { return lhs.value < rhs.value || (lhs.value == rhs.value && lhs.strict && !rhs.strict); }

    /// The tighter of two upper bounds (tighter), and of two lower bounds (the greater value; at equal values the strict
    /// one).
    [[nodiscard]] static constexpr TemporalBound tighter_upper(TemporalBound lhs, TemporalBound rhs) noexcept { return tighter(lhs, rhs) ? lhs : rhs; }

    [[nodiscard]] static constexpr TemporalBound tighter_lower(TemporalBound lhs, TemporalBound rhs) noexcept
    { return lhs.value > rhs.value || (lhs.value == rhs.value && lhs.strict && !rhs.strict) ? lhs : rhs; }

    /// Whether some value lies at or above `lower` and at or below `upper`, each excluded where it is strict.
    [[nodiscard]] static constexpr bool admits(TemporalBound lower, TemporalBound upper) noexcept
    { return lower.value < upper.value || (lower.value == upper.value && !lower.strict && !upper.strict); }

    static constexpr std::string_view name = "TemporalBound";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"value", &TemporalBound::value>, urd::field<"strict", &TemporalBound::strict>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A simple temporal network in minimal form: timepoints t_0 (the origin, time 0), t_1, ... and, for each ordered pair, the
/// tightest bound d(i, j) on t_j - t_i that its constraints imply (TemporalBound: <= or <; infinity: unbounded). Kept
/// closed (all-pairs shortest paths, strictness carried along) under each new constraint, so that consistency, the
/// earliest and latest time of a timepoint, and the projection onto a subset of timepoints (exact for simple temporal
/// networks) are reads. The distances and their strictness are pooled urd sequences, row by row.
class TemporalNetwork
{
public:
    /// The separation of interfering happenings (PDDL 2.1's epsilon), and how far inside a strict bound a schedule
    /// chooses a time (earliest_time).
    static constexpr ygg::float_t epsilon = static_cast<ygg::float_t>(0.001);
    static constexpr ygg::float_t infinity = std::numeric_limits<ygg::float_t>::infinity();
    /// No bound.
    static constexpr TemporalBound unbounded = TemporalBound { infinity, false };

    /// The network of the origin alone.
    TemporalNetwork() { clear(); }

    /// Back to the origin alone; buffers kept.
    void clear()
    {
        m_size = 1;
        m_distances.assign(1, 0);
        m_strict.assign(1, 0);
    }

    [[nodiscard]] std::size_t size() const noexcept { return m_size; }

    /// The tightest bound on t_j - t_i.
    [[nodiscard]] TemporalBound distance(std::size_t i, std::size_t j) const noexcept
    { return TemporalBound { m_distances[(i * m_size) + j], m_strict[(i * m_size) + j] != 0 }; }

    /// The earliest time of t_i (its lower bound relative to the origin: t_i >= value, or > value where strict).
    [[nodiscard]] TemporalBound earliest(std::size_t i) const noexcept
    {
        const auto back = distance(i, 0);
        return TemporalBound { -back.value, back.strict };
    }

    /// The latest time of t_i (t_i <= value, or < value where strict; infinity: unbounded).
    [[nodiscard]] TemporalBound latest(std::size_t i) const noexcept { return distance(0, i); }

    /// The time a schedule gives t_i at its earliest: earliest(i), epsilon later where that bound is strict (so it lies
    /// inside the open interval).
    [[nodiscard]] ygg::float_t earliest_time(std::size_t i) const noexcept
    {
        const auto bound = earliest(i);
        return bound.strict ? bound.value + epsilon : bound.value;
    }

    /// The makespan of its earliest schedule: the latest earliest time of a timepoint (0 for the origin alone).
    [[nodiscard]] ygg::float_t makespan() const noexcept
    {
        auto latest_time = ygg::float_t { 0 };
        for (std::size_t t = 0; t < m_size; ++t)
            latest_time = std::max(latest_time, earliest_time(t));
        return latest_time;
    }

    /// Whether `times` (one per timepoint) meets every bound t_j - t_i of the network, as it decides a bound: within its
    /// tolerance, a strict one excluding its value.
    [[nodiscard]] bool admits(std::span<const ygg::float_t> times) const
    {
        for (std::size_t i = 0; i < m_size; ++i)
            for (std::size_t j = 0; j < m_size; ++j)
            {
                const auto bound = distance(i, j);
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

    /// The distances' values and their strictness (1: strict), row by row (what a state stores).
    [[nodiscard]] std::span<const ygg::float_t> distances() const noexcept { return m_distances; }

    [[nodiscard]] std::span<const std::uint8_t> strictness() const noexcept { return m_strict; }

    /// Takes a stored network of `size` timepoints from its packed form, each distance's value `value(packed)`, its
    /// strictness `strict(position)` (position: its index row by row).
    template<typename Packed, typename Value, typename Strict>
    void assign(std::size_t size, std::span<const Packed> packed, Value value, Strict strict)
    {
        m_size = size;
        m_distances.clear();
        m_strict.clear();
        for (const auto each : packed)
            m_distances.push_back(value(each));
        for (std::size_t position = 0; position < packed.size(); ++position)
            m_strict.push_back(strict(position) ? 1 : 0);
    }

    /// A new timepoint, unconstrained but not before the origin (time never runs backwards): its index.
    std::size_t add_timepoint()
    {
        const auto old_size = m_size;
        const auto new_size = m_size + 1;
        m_distances.resize(new_size * new_size, infinity);
        m_strict.resize(new_size * new_size, 0);
        // In place: each row moves to its wider place, the last first (a cell's new position is at or after its old one,
        // and after every cell still to move).
        for (std::size_t i = old_size; i-- > 0;)
            for (std::size_t j = old_size; j-- > 0;)
            {
                m_distances[(i * new_size) + j] = m_distances[(i * old_size) + j];
                m_strict[(i * new_size) + j] = m_strict[(i * old_size) + j];
            }
        for (std::size_t k = 0; k < new_size; ++k)
        {
            m_distances[(old_size * new_size) + k] = infinity;
            m_strict[(old_size * new_size) + k] = 0;
            m_distances[(k * new_size) + old_size] = infinity;
            m_strict[(k * new_size) + old_size] = 0;
        }
        m_distances[(old_size * new_size) + old_size] = 0;
        m_size = new_size;
        // t_new >= t_0: t_0 - t_new <= 0. A fresh timepoint keeps the network consistent.
        static_cast<void>(constrain(old_size, 0, TemporalBound { 0, false }));
        return old_size;
    }

    /// Adds t_j - t_i <= bound (< where strict) and closes the network again (O(n^2)); false, with the network unchanged,
    /// if that is inconsistent: a cycle of negative value, or of value 0 with a strict edge.
    [[nodiscard]] bool constrain(std::size_t i, std::size_t j, TemporalBound bound)
    {
        if (!TemporalBound::tighter(bound, distance(i, j)))
            return true;
        // A cycle through the new edge: t_i - t_j <= d(j, i) and t_j - t_i <= bound.
        const auto cycle = distance(j, i) + bound;
        if (cycle.value < -tolerance(bound.value) || (cycle.strict && cycle.value <= tolerance(bound.value)))
            return false;
        for (std::size_t a = 0; a < m_size; ++a)
        {
            const auto to_i = distance(a, i);
            if (to_i.value == infinity)
                continue;
            for (std::size_t b = 0; b < m_size; ++b)
            {
                const auto from_j = distance(j, b);
                if (from_j.value == infinity)
                    continue;
                const auto through = to_i + bound + from_j;
                if (TemporalBound::tighter(through, distance(a, b)))
                {
                    m_distances[(a * m_size) + b] = through.value;
                    m_strict[(a * m_size) + b] = through.strict ? 1 : 0;
                }
            }
        }
        return true;
    }

    /// Requires lower <= t_j - t_i <= upper (each < where strict; either may be infinite); false, with the network
    /// possibly tightened by the first bound, if inconsistent: callers drop the network then.
    [[nodiscard]] bool constrain_between(std::size_t i, std::size_t j, TemporalBound lower, TemporalBound upper)
    { return constrain(i, j, upper) && (lower.value == -infinity || constrain(j, i, TemporalBound { -lower.value, lower.strict })); }

    /// A network's distances and their strictness, row by row: what it stores, and what a projection is written into.
    using Distances = urd::Store<urd::sequence<ygg::float_t>>;
    using Strictness = urd::Store<urd::sequence<std::uint8_t>>;

    /// Keeps only the timepoints `kept` (the origin first), in that order: the minimal network restricted to them, which
    /// implies exactly what the full one implies about them. Written into `distances` and `strictness` (the caller's,
    /// pooled), which it then takes: the caller gets the old ones back, their capacity kept.
    void project(std::span<const std::size_t> kept, Distances& distances, Strictness& strictness)
    {
        const auto new_size = kept.size();
        distances.resize(new_size * new_size);
        strictness.resize(new_size * new_size);
        for (std::size_t a = 0; a < new_size; ++a)
            for (std::size_t b = 0; b < new_size; ++b)
            {
                const auto bound = distance(kept[a], kept[b]);
                distances[(a * new_size) + b] = bound.value;
                strictness[(a * new_size) + b] = bound.strict ? 1 : 0;
            }
        m_distances.swap(distances);
        m_strict.swap(strictness);
        m_size = new_size;
    }

    /// Its time points' number and their pairwise distances and strictness (the origin first), as it is identified and
    /// serialized.
    static constexpr std::string_view name = "TemporalNetwork";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"size", &TemporalNetwork::m_size>,
                           urd::field<"distances", &TemporalNetwork::m_distances>,
                           urd::field<"strictness", &TemporalNetwork::m_strict>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

private:
    static ygg::float_t tolerance(ygg::float_t bound) noexcept { return ygg::FloatTolerance<ygg::float_t>::tolerance(bound, 0); }

    std::size_t m_size = 1;
    urd::Store<urd::sequence<ygg::float_t>> m_distances;
    urd::Store<urd::sequence<std::uint8_t>> m_strict;
};

}

#endif
