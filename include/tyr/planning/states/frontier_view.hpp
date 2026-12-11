// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_FRONTIER_VIEW_HPP_
#define TYR_PLANNING_STATES_FRONTIER_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_data.hpp"

#include <urd/elements/view.hpp>

/// A frontier read: its lists of entries.
template<typename V>
struct urd::view_mixin<::tyr::planning::Frontier, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) writers() const noexcept { return self().template member<&urd::record_of<V>::writers>(); }

    [[nodiscard]] decltype(auto) readers() const noexcept { return self().template member<&urd::record_of<V>::readers>(); }

    [[nodiscard]] decltype(auto) over_all() const noexcept { return self().template member<&urd::record_of<V>::over_all>(); }

    [[nodiscard]] decltype(auto) invariant_ends() const noexcept { return self().template member<&urd::record_of<V>::invariant_ends>(); }

    [[nodiscard]] decltype(auto) numeric_writers() const noexcept { return self().template member<&urd::record_of<V>::numeric_writers>(); }

    [[nodiscard]] decltype(auto) numeric_readers() const noexcept { return self().template member<&urd::record_of<V>::numeric_readers>(); }

    [[nodiscard]] decltype(auto) every_readers() const noexcept { return self().template member<&urd::record_of<V>::every_readers>(); }

    [[nodiscard]] decltype(auto) every_over_all() const noexcept { return self().template member<&urd::record_of<V>::every_over_all>(); }
};

#endif
