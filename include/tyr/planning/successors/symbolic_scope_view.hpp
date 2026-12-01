// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_VIEW_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/symbolic_scope_data.hpp"

#include <urd/elements/view.hpp>

/// A symbolic scope read (a builder's): what its transition's evaluation added.
template<typename V>
struct urd::view_mixin<::tyr::planning::SymbolicScope, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) variable() const noexcept { return self().template member<&urd::record_of<V>::variable>(); }
    [[nodiscard]] decltype(auto) fixed() const noexcept { return self().template member<&urd::record_of<V>::fixed>(); }
    [[nodiscard]] decltype(auto) nodes() const noexcept { return self().template member<&urd::record_of<V>::nodes>(); }
    [[nodiscard]] decltype(auto) written() const noexcept { return self().template member<&urd::record_of<V>::written>(); }
    [[nodiscard]] decltype(auto) constraints() const noexcept { return self().template member<&urd::record_of<V>::constraints>(); }
    [[nodiscard]] decltype(auto) pending_total_cost() const noexcept { return self().template member<&urd::record_of<V>::pending_total_cost>(); }
};

#endif
