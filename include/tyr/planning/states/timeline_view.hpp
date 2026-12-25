// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_VIEW_HPP_
#define TYR_PLANNING_STATES_TIMELINE_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_view.hpp"
#include "tyr/planning/states/open_action_view.hpp"
#include "tyr/planning/states/temporal_network_view.hpp"
#include "tyr/planning/states/timeline_data.hpp"

#include <urd/elements/view.hpp>

/// A timeline read (a stored one, or a builder's): its parts, its open actions, network and frontier as theirs.
template<typename V>
struct urd::view_mixin<::tyr::planning::Timeline, V>
{
    [[nodiscard]] decltype(auto) open() const noexcept { return member<&record_of<V>::open>(*this); }

    [[nodiscard]] decltype(auto) frontier() const noexcept { return member<&record_of<V>::frontier>(*this); }

    [[nodiscard]] decltype(auto) next_timed_literal() const noexcept { return member<&record_of<V>::next_timed_literal>(*this); }

    [[nodiscard]] decltype(auto) network() const noexcept { return member<&record_of<V>::network>(*this); }
};

#endif
