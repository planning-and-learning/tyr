// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DURATIVE_ACTION_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_DURATIVE_ACTION_VIEW_HPP_

#include "tyr/formalism/formatter.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/durative_action_data.hpp"

#include <concepts>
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

    /// Its parameters: its start's.
    auto arity() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return start().arity(); }

    auto min_durations() const noexcept { return self().template member<&urd::record_of<V>::min_durations>(); }

    auto strict_min_durations() const noexcept { return self().template member<&urd::record_of<V>::strict_min_durations>(); }

    auto max_durations() const noexcept { return self().template member<&urd::record_of<V>::max_durations>(); }

    auto strict_max_durations() const noexcept { return self().template member<&urd::record_of<V>::strict_max_durations>(); }

    auto end_min_durations() const noexcept { return self().template member<&urd::record_of<V>::end_min_durations>(); }

    auto end_strict_min_durations() const noexcept { return self().template member<&urd::record_of<V>::end_strict_min_durations>(); }

    auto end_max_durations() const noexcept { return self().template member<&urd::record_of<V>::end_max_durations>(); }

    auto end_strict_max_durations() const noexcept { return self().template member<&urd::record_of<V>::end_strict_max_durations>(); }

    auto over_all() const noexcept { return self().template member<&urd::record_of<V>::over_all>(); }

    auto end_condition() const noexcept { return self().template member<&urd::record_of<V>::end_condition>(); }

    auto end_effects() const noexcept { return self().template member<&urd::record_of<V>::end_effects>(); }

    auto end_choices() const noexcept
        requires ::tyr::NatureEnvironment<E>
    { return self().template member<&urd::record_of<V>::end_choices>(); }

    /// Its conditional effects at its end whose condition is timed earlier too (PDDL 2.1's (when (at start c) (at end e)),
    /// and over all): each's condition is the part at its end; the part at its start and the part over all are the
    /// position's in the two lists below. A start records the ones whose start part holds (an open action's enabled
    /// effects); one whose over-all part fails while the action runs is disabled; the end applies those still enabled
    /// whose end part holds.
    auto timed_effects() const noexcept { return self().template member<&urd::record_of<V>::timed_effects>(); }

    auto timed_effect_start_conditions() const noexcept { return self().template member<&urd::record_of<V>::timed_effect_start_conditions>(); }

    auto timed_effect_over_all_conditions() const noexcept { return self().template member<&urd::record_of<V>::timed_effect_over_all_conditions>(); }

    /// Its preferences at its end (PDDL 3: a preference of its end condition), each a violation where it fails. A ground
    /// durative action has none of its own: they are read from the lifted one its start's row names.
    auto end_preferences() const noexcept { return self().template member<&urd::record_of<V>::end_preferences>(); }
};
}  // namespace urd

/// A durative action: (:durative-action its start's name :duration (...) :over-all C :end-condition C :end-effect E
/// :timed-effect (...)); its start, with its condition and effects at the start, is written among the actions.
template<tyr::TaskKind T, tyr::EnvironmentTag E>
struct fmt::formatter<urd::index_view<tyr::formalism::DurativeAction<T, E>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::DurativeAction<T, E>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
