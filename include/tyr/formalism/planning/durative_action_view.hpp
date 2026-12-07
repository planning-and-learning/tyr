// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DURATIVE_ACTION_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_DURATIVE_ACTION_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/formatter.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/duration_bounds_view.hpp"
#include "tyr/formalism/planning/durative_action_data.hpp"
#include "tyr/formalism/planning/timed_effect_view.hpp"

#include <urd/elements/view.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::EnvironmentTag E, typename V>
struct view_mixin<::tyr::formalism::DurativeAction<T, E>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    /// Its start: the instantaneous action a start applies (its condition, effects and choices at the start).
    auto start() const noexcept { return self().template member<&urd::record_of<V>::start>(); }

    /// Its end: the instantaneous action its end applies (its condition, effects and choices at the end), its variables
    /// the start's.
    auto end() const noexcept { return self().template member<&urd::record_of<V>::end>(); }

    /// The bounds on its duration evaluated when it starts.
    auto start_bounds() const noexcept { return self().template member<&urd::record_of<V>::start_bounds>(); }

    /// The bounds on its duration evaluated when it ends (a duration constraint timed at its end).
    auto end_bounds() const noexcept { return self().template member<&urd::record_of<V>::end_bounds>(); }

    /// The condition that holds while it runs.
    auto over_all() const noexcept { return self().template member<&urd::record_of<V>::over_all>(); }

    /// Its conditional effects at its end whose condition is timed earlier too (TimedEffect): a start records the ones whose
    /// start part holds (an open action's enabled effects); one whose over-all part fails while it runs is disabled; the end
    /// applies those still enabled whose end part holds.
    auto timed_effects() const noexcept { return self().template member<&urd::record_of<V>::timed_effects>(); }
};
}  // namespace urd

/// A durative action: (:durative-action its start's name :duration (...) :over-all C :end (...) :timed-effect (...)); its
/// start, with its condition and effects at the start, is written among the actions.
template<tyr::TaskKind T, tyr::EnvironmentTag E>
struct fmt::formatter<urd::index_view<tyr::formalism::DurativeAction<T, E>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::DurativeAction<T, E>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
