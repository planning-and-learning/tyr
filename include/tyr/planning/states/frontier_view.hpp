// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_FRONTIER_VIEW_HPP_
#define TYR_PLANNING_STATES_FRONTIER_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_data.hpp"

#include <urd/elements/view.hpp>

/// A frontier read: its entries, by variable and by term, and its readers of every variable.
template<typename V>
struct urd::view_mixin<::tyr::planning::Frontier, V>
{
    [[nodiscard]] decltype(auto) variables() const noexcept { return member<&record_of<V>::variables>(*this); }

    [[nodiscard]] decltype(auto) terms() const noexcept { return member<&record_of<V>::terms>(*this); }

    [[nodiscard]] decltype(auto) every_readers() const noexcept { return member<&record_of<V>::every_readers>(*this); }
};

#endif
