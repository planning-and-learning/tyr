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
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto min() const noexcept { return self().template member<&urd::record_of<V>::min>(); }

    auto strict_min() const noexcept { return self().template member<&urd::record_of<V>::strict_min>(); }

    auto max() const noexcept { return self().template member<&urd::record_of<V>::max>(); }

    auto strict_max() const noexcept { return self().template member<&urd::record_of<V>::strict_max>(); }
};

#endif
