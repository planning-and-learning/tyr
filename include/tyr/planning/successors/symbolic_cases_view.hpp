// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_VIEW_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/symbolic_cases_data.hpp"

#include <urd/elements/view.hpp>

/// A transition's case read (a builder's): its sides and what it decided.
template<typename V>
struct urd::view_mixin<::tyr::planning::SymbolicCases, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) sides() const noexcept { return self().template member<&urd::record_of<V>::sides>(); }
    [[nodiscard]] decltype(auto) decided() const noexcept { return self().template member<&urd::record_of<V>::decided>(); }
    [[nodiscard]] decltype(auto) time_decisions() const noexcept { return self().template member<&urd::record_of<V>::time_decisions>(); }
    [[nodiscard]] decltype(auto) decisions() const noexcept { return self().template member<&urd::record_of<V>::decisions>(); }
    [[nodiscard]] decltype(auto) decision_nodes() const noexcept { return self().template member<&urd::record_of<V>::decision_nodes>(); }
};

#endif
