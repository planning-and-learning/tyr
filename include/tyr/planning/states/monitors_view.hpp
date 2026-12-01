// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_MONITORS_VIEW_HPP_
#define TYR_PLANNING_STATES_MONITORS_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/monitors_data.hpp"

#include <urd/elements/view.hpp>

/// Monitors read: their entries and preference violations.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::Monitors<Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) entries() const noexcept { return self().template member<&urd::record_of<V>::entries>(); }

    [[nodiscard]] decltype(auto) counts() const noexcept { return self().template member<&urd::record_of<V>::counts>(); }
};

#endif
