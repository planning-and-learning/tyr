// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_VIEW_HPP_
#define TYR_PLANNING_STATES_TIMELINE_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_view.hpp"
#include "tyr/planning/states/temporal_network_view.hpp"
#include "tyr/planning/states/timeline_data.hpp"

#include <urd/elements/view.hpp>

/// A timeline read (a stored one, or a builder's): its parts, an open action's binding read through the formalism
/// repository, its network and frontier as theirs.
template<typename V>
struct urd::view_mixin<::tyr::planning::Timeline, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) open() const noexcept { return self().template member<&urd::record_of<V>::open>(); }

    [[nodiscard]] decltype(auto) frontier() const noexcept { return self().template member<&urd::record_of<V>::frontier>(); }

    [[nodiscard]] decltype(auto) next_timed_literal() const noexcept { return self().template member<&urd::record_of<V>::next_timed_literal>(); }

    [[nodiscard]] decltype(auto) network() const noexcept { return self().template member<&urd::record_of<V>::network>(); }

    [[nodiscard]] decltype(auto) durations() const noexcept { return self().template member<&urd::record_of<V>::durations>(); }

    [[nodiscard]] decltype(auto) nodes() const noexcept { return self().template member<&urd::record_of<V>::nodes>(); }

    [[nodiscard]] decltype(auto) values() const noexcept { return self().template member<&urd::record_of<V>::values>(); }

    [[nodiscard]] decltype(auto) constraints() const noexcept { return self().template member<&urd::record_of<V>::constraints>(); }

    [[nodiscard]] decltype(auto) pending_total_cost() const noexcept { return self().template member<&urd::record_of<V>::pending_total_cost>(); }

    [[nodiscard]] decltype(auto) enabled() const noexcept { return self().template member<&urd::record_of<V>::enabled>(); }

    [[nodiscard]] decltype(auto) enabled_objects() const noexcept { return self().template member<&urd::record_of<V>::enabled_objects>(); }
};

#endif
