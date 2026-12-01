// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_VIEW_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/transition_data.hpp"

#include <urd/elements/view.hpp>

/// A transition's label: its kind, its action binding, the open action it ends, and its case (SymbolicCasesBuilder).
template<typename V>
struct urd::view_mixin<::tyr::planning::Transition, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto kind() const noexcept { return self().template member<&urd::record_of<V>::kind>(); }

    [[nodiscard]] auto binding() const noexcept { return self().template member<&urd::record_of<V>::binding>(); }

    [[nodiscard]] auto open() const noexcept { return self().template member<&urd::record_of<V>::open>(); }

    [[nodiscard]] auto branch() const noexcept { return self().template member<&urd::record_of<V>::branch>(); }
};

#endif
