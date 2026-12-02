// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TIMED_EFFECT_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_TIMED_EFFECT_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/timed_effect_data.hpp"

#include <urd/elements/view.hpp>

/// A conditional effect at a durative action's end timed earlier too: its parts at the start and over all, and the effect.
template<::tyr::TaskKind T, typename V>
struct urd::view_mixin<::tyr::formalism::TimedEffect<T>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto start_condition() const noexcept { return self().template member<&urd::record_of<V>::start_condition>(); }

    auto over_all_condition() const noexcept { return self().template member<&urd::record_of<V>::over_all_condition>(); }

    auto effect() const noexcept { return self().template member<&urd::record_of<V>::effect>(); }
};

#endif
