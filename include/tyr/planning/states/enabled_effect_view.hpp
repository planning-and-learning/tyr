// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_ENABLED_EFFECT_VIEW_HPP_
#define TYR_PLANNING_STATES_ENABLED_EFFECT_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/enabled_effect_data.hpp"

#include <urd/elements/view.hpp>

/// An enabled timed effect read: its effect's position and its objects.
template<typename V>
struct urd::view_mixin<::tyr::planning::EnabledEffect, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) effect() const noexcept { return self().template member<&urd::record_of<V>::effect>(); }

    [[nodiscard]] decltype(auto) objects() const noexcept { return self().template member<&urd::record_of<V>::objects>(); }
};

#endif
