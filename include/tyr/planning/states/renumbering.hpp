// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_RENUMBERING_HPP_
#define TYR_PLANNING_STATES_RENUMBERING_HPP_

#include <cstddef>
#include <limits>
#include <span>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// Which of `size` positions of type P (a strong position: Timepoint, DurationPosition) a projection keeps, and their new
/// positions: numbered in the order they are first kept. Pooled as a record is (ygg::Buffers empties its fields, their
/// capacity kept).
template<typename P>
struct Renumbering
{
    /// Each old position's new one (unassigned where not kept).
    urd::Store<urd::sequence<P>> positions;
    /// The old positions kept, by their new ones.
    urd::Store<urd::sequence<P>> kept;

    /// Starts over for `size` old positions, none kept.
    void assign(std::size_t size)
    {
        positions.assign(size, unassigned);
        kept.clear();
    }

    /// The new position of `old`, kept from now on.
    P keep(P old)
    {
        auto& position = positions[old.value];
        if (position == unassigned)
        {
            position = P(static_cast<typename P::value_type>(kept.size()));
            kept.push_back(old);
        }
        return position;
    }

    static constexpr P unassigned = P(std::numeric_limits<typename P::value_type>::max());

    static constexpr std::string_view name = "Renumbering";

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"positions", &Renumbering::positions>, urd::field<"kept", &Renumbering::kept>> {}; }
};

}

#endif
