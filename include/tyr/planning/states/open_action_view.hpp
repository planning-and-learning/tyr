// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_OPEN_ACTION_VIEW_HPP_
#define TYR_PLANNING_STATES_OPEN_ACTION_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/enabled_effect_view.hpp"
#include "tyr/planning/states/open_action_data.hpp"

#include <urd/elements/view.hpp>

/// An open action read: its binding's key, its start, its duration bounds, its enabled timed effects and what it
/// protects.
template<typename V>
struct urd::view_mixin<::tyr::planning::OpenAction, V>
{
    [[nodiscard]] decltype(auto) action() const noexcept { return member<&record_of<V>::action>(*this); }

    [[nodiscard]] decltype(auto) start() const noexcept { return member<&record_of<V>::start>(*this); }

    [[nodiscard]] decltype(auto) duration() const noexcept { return member<&record_of<V>::duration>(*this); }

    [[nodiscard]] decltype(auto) enabled() const noexcept { return member<&record_of<V>::enabled>(*this); }

    [[nodiscard]] decltype(auto) over_all() const noexcept { return member<&record_of<V>::over_all>(*this); }

    [[nodiscard]] decltype(auto) protects_every() const noexcept { return member<&record_of<V>::protects_every>(*this); }
};

#endif
