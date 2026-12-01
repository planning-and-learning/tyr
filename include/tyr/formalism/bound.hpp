// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_BOUND_HPP_
#define TYR_FORMALISM_BOUND_HPP_

#include <compare>
#include <limits>
#include <optional>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::formalism
{

/// The value of no bound.
inline constexpr ygg::float_t infinity = std::numeric_limits<ygg::float_t>::infinity();

/// A bound on a value: at most `value` (less than it where `strict`) as an upper bound, at least it (more than it) as a
/// lower bound; what a duration constraint gives (< and > strict) and what a difference of timepoints meets.
/// Bounds add as their values do, strict if either is. Compared (<=>) by value, then strictness: an order for canonical
/// sorting, not tightness (tighter).
struct Bound
{
    ygg::float_t value = 0;
    bool strict = false;

    friend constexpr Bound operator+(Bound lhs, Bound rhs) noexcept { return Bound { lhs.value + rhs.value, lhs.strict || rhs.strict }; }

    friend constexpr bool operator==(const Bound&, const Bound&) = default;
    friend constexpr auto operator<=>(const Bound&, const Bound&) = default;

    /// Whether `lhs`, as an upper bound, is tighter than `rhs`: a smaller value, or the same value, strict where `rhs` is
    /// not.
    [[nodiscard]] static constexpr bool tighter(Bound lhs, Bound rhs) noexcept
    { return lhs.value < rhs.value || (lhs.value == rhs.value && lhs.strict && !rhs.strict); }

    /// The tighter of two upper bounds (tighter), and of two lower bounds (the greater value; at equal values the strict
    /// one).
    [[nodiscard]] static constexpr Bound tighter_upper(Bound lhs, Bound rhs) noexcept { return tighter(lhs, rhs) ? lhs : rhs; }

    [[nodiscard]] static constexpr Bound tighter_lower(Bound lhs, Bound rhs) noexcept
    { return lhs.value > rhs.value || (lhs.value == rhs.value && lhs.strict && !rhs.strict) ? lhs : rhs; }

    /// Whether some value lies at or above `lower` and at or below `upper`, each excluded where it is strict.
    [[nodiscard]] static constexpr bool admits(Bound lower, Bound upper) noexcept
    { return lower.value < upper.value || (lower.value == upper.value && !lower.strict && !upper.strict); }

    /// The one value within [lower, upper] where the bounds admit only it (equal, neither strict); none otherwise.
    [[nodiscard]] static constexpr std::optional<ygg::float_t> point(Bound lower, Bound upper) noexcept
    {
        if (!lower.strict && !upper.strict && lower.value == upper.value)
            return lower.value;
        return std::nullopt;
    }

    /// A value within [lower, upper] (strict ends inside it): its point where it is one, its middle where it is bounded,
    /// one past its lower end otherwise.
    [[nodiscard]] static constexpr ygg::float_t within(Bound lower, Bound upper) noexcept
    {
        if (upper.value == infinity)
            return lower.value + 1;
        if (const auto only = point(lower, upper); only.has_value())
            return *only;
        return (lower.value + upper.value) / 2;
    }

    static constexpr std::string_view name = "Bound";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"value", &Bound::value>, urd::field<"strict", &Bound::strict>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<Bound>(); }
};

/// No bound.
inline constexpr Bound unbounded = Bound { infinity, false };

}

#endif
