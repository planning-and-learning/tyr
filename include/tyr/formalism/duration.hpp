// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DURATION_HPP_
#define TYR_FORMALISM_DURATION_HPP_

#include <compare>
#include <fmt/base.h>
#include <string_view>
#include <urd/elements/concepts.hpp>

namespace tyr::formalism
{
/// ?duration: the duration of the durative action whose condition, duration constraint or effect reads it (a value of no
/// record: the action it belongs to is the one that holds the expression). A state that has started the action gives it
/// a value once its bounds fix it, and a solver variable over its bounds until then.
struct Duration
{
    friend constexpr bool operator==(const Duration&, const Duration&) = default;
    friend constexpr auto operator<=>(const Duration&, const Duration&) = default;

    static constexpr std::string_view name = "Duration";

    /// None: it serializes as an empty object.
    static constexpr auto fields() noexcept { return urd::Fields<> {}; }

    static constexpr auto identifying_members() noexcept { return urd::Members<> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<Duration>(); }
};

}

/// ?duration, as PDDL writes it.
template<>
struct fmt::formatter<tyr::formalism::Duration, char>
{
    constexpr fmt::format_parse_context::iterator parse(fmt::format_parse_context& context) const { return context.begin(); }

    fmt::format_context::iterator format(const tyr::formalism::Duration& value, fmt::format_context& context) const;
};

#endif
