// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DURATION_BOUNDS_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_DURATION_BOUNDS_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/duration_bounds_data.hpp"

#include <urd/elements/view.hpp>

/// The bounds on a duration at one instant: its lower and upper bounds, the strict ones apart.
template<::tyr::TaskKind T, typename V>
struct urd::view_mixin<::tyr::formalism::DurationBounds<T>, V>
{
    auto min() const noexcept { return member<&record_of<V>::min>(*this); }

    auto strict_min() const noexcept { return member<&record_of<V>::strict_min>(*this); }

    auto max() const noexcept { return member<&record_of<V>::max>(*this); }

    auto strict_max() const noexcept { return member<&record_of<V>::strict_max>(*this); }
};

#endif
