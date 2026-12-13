// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_EFFECTS_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_EFFECTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"

#include <concepts>
#include <cstddef>
#include <span>
#include <urd/elements/view.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>

namespace tyr::formalism
{
/// One level of where an effect of an action is: a choice's position among the choices that hold it (the action's, or
/// an outcome's), and the outcome's position among the choice's outcomes.
struct OutcomeStep
{
    std::size_t choice = 0;
    std::size_t outcome = 0;

    friend bool operator==(const OutcomeStep&, const OutcomeStep&) = default;
};

/// Where an effect of an action is, outermost choice first: empty for one of the action's own effects. The effect happens
/// only if nature picks each outcome on its path; two effects happen together only if their paths do not part at one
/// choice (same steps up to a step with the same choice and another outcome).
using OutcomePath = std::span<const OutcomeStep>;

/// A callback of an effect walk that takes each effect's path, `f(effect, path)`. One that takes only the effect,
/// `f(effect)`, keeps no path: the walk then allocates nothing.
template<typename F, typename T>
concept OutcomePathCallback = TaskKind<T> && std::invocable<F&, ConditionalEffectView<T>, OutcomePath>;

namespace detail
{
template<TaskKind T, typename F>
void call(F& f, ConditionalEffectView<T> effect, const urd::Store<urd::sequence<OutcomeStep>>& path)
{
    if constexpr (OutcomePathCallback<F, T>)
        f(effect, OutcomePath(path));
    else
        f(effect);
}

template<TaskKind T, typename Choices, typename F>
void for_each_choice_effect(Choices choices, urd::Store<urd::sequence<OutcomeStep>>& path, F& f)
{
    for (std::size_t c = 0; c < choices.size(); ++c)
        urd::visit_view(choices[static_cast<std::ptrdiff_t>(c)],
                        [&](auto choice)
                        {
                            const auto outcomes = choice.outcomes();
                            for (std::size_t o = 0; o < outcomes.size(); ++o)
                            {
                                const auto outcome = outcomes[static_cast<std::ptrdiff_t>(o)];
                                if constexpr (OutcomePathCallback<F, T>)
                                    path.push_back(OutcomeStep { c, o });
                                for (const auto effect : outcome.effects())
                                    call<T>(f, effect, path);
                                for_each_choice_effect<T>(outcome.choices(), path, f);
                                if constexpr (OutcomePathCallback<F, T>)
                                    path.pop_back();
                            }
                        });
}
}  // namespace detail

/// Calls `f(effect, path)` (or `f(effect)`: OutcomePathCallback) for each flat conditional effect of `outcome`: its own effects, then those of every outcome of
/// its choices, nested ones too (the path from `outcome` on).
template<TaskKind T, NatureEnvironment E, typename F>
void for_each_effect(OutcomeView<T, E> outcome, F f)
{
    auto path = urd::Store<urd::sequence<OutcomeStep>> {};
    for (const auto effect : outcome.effects())
        detail::call<T>(f, effect, path);
    detail::for_each_choice_effect<T>(outcome.choices(), path, f);
}

/// Calls `f(effect, path)` for each flat conditional effect the action may apply: its own effects (a durative action's
/// start's), then those of every outcome of its choices, nested ones too. Each is self-contained (its variables and
/// condition include those of the choices it is nested in).
template<TaskKind T, EnvironmentTag E, typename F>
void for_each_effect(ActionView<T, E> action, F f)
{
    auto path = urd::Store<urd::sequence<OutcomeStep>> {};
    for (const auto effect : action.effects())
        detail::call<T>(f, effect, path);
    if constexpr (NatureEnvironment<E>)
        detail::for_each_choice_effect<T>(action.choices(), path, f);
}

/// Calls `f(effect, path)` for each flat conditional effect a durative action applies after its start: its end's
/// (for_each_effect), then its timed effects. The path does not tell them from its start's: what needs to (invariant
/// synthesis) does not run on durative actions.
template<TaskKind T, EnvironmentTag E, typename F>
void for_each_effect(DurativeActionView<T, E> durative_action, F f)
{
    for_each_effect(durative_action.end(), f);
    auto path = urd::Store<urd::sequence<OutcomeStep>> {};
    for (const auto timed : durative_action.timed_effects())
        detail::call<T>(f, timed.effect(), path);
}

/// Calls `f(effect, path)` for each flat conditional effect of the instantaneous action `action` (for_each_effect).
template<InstantaneousActionRecordView V, typename F>
void for_each_snap_effect(V action, F f)
{ for_each_effect(action, f); }

/// Calls `f(effect, path)` for each flat conditional effect of the durative action `action`: its start's, then those
/// after its start.
template<DurativeActionRecordView V, typename F>
void for_each_snap_effect(V action, F f)
{
    for_each_effect(action.start(), f);
    for_each_effect(action, f);
}

/// Calls `f(effect, path)` for each flat conditional effect of what `action` is (for_each_snap_effect).
template<TaskKind T, typename F>
void for_each_effect(ActionVariantView<T> action, F f)
{
    std::visit([&](auto concrete) { for_each_snap_effect(concrete, f); }, action.variant());
}
}  // namespace tyr::formalism

#endif
