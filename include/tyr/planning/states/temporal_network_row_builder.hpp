// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TEMPORAL_NETWORK_ROW_BUILDER_HPP_
#define TYR_PLANNING_STATES_TEMPORAL_NETWORK_ROW_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/temporal_network_row_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <cstddef>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// A row of a temporal network being built (temporal_network_row_data.hpp): its bound into each timepoint, by position.
template<typename C>
struct builder<::tyr::planning::TemporalNetworkRow, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::key<::tyr::planning::TemporalNetworkRow> index;
    urd::Store<urd::sequence<::tyr::formalism::Bound>> bounds;

    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// The bound into the timepoint at position `j`.
    [[nodiscard]] ::tyr::formalism::Bound& operator[](std::size_t j) noexcept { return bounds[j]; }

    [[nodiscard]] const ::tyr::formalism::Bound& operator[](std::size_t j) const noexcept { return bounds[j]; }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"bounds", &builder::bounds>> {}; }
};

}  // namespace urd

#endif
