// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TEMPORAL_NETWORK_ROW_VIEW_HPP_
#define TYR_PLANNING_STATES_TEMPORAL_NETWORK_ROW_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/temporal_network_row_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <cstddef>
#include <urd/elements/view.hpp>

/// A row of a temporal network read (a stored one, or a builder's): its bounds by position.
template<typename V>
struct urd::view_mixin<::tyr::planning::TemporalNetworkRow, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) bounds() const noexcept { return self().template member<&urd::record_of<V>::bounds>(); }

    /// The bound into the timepoint at position `j` (j < bounds().size()).
    [[nodiscard]] ::tyr::formalism::Bound operator[](std::size_t j) const noexcept { return bounds()[j]; }
};

#endif
