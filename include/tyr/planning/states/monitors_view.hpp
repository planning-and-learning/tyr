// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_MONITORS_VIEW_HPP_
#define TYR_PLANNING_STATES_MONITORS_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/monitors_data.hpp"

#include <urd/elements/view.hpp>

/// Monitors read: their entries, objects, anchors and preference violations.
template<typename V>
struct urd::view_mixin<::tyr::planning::Monitors, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) entries() const noexcept { return self().template member<&urd::record_of<V>::entries>(); }

    [[nodiscard]] decltype(auto) objects() const noexcept { return self().template member<&urd::record_of<V>::objects>(); }

    [[nodiscard]] decltype(auto) anchors() const noexcept { return self().template member<&urd::record_of<V>::anchors>(); }

    [[nodiscard]] decltype(auto) counts() const noexcept { return self().template member<&urd::record_of<V>::counts>(); }
};

#endif
