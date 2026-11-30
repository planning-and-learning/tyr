// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ENVIRONMENT_ACTIONS_HPP_
#define TYR_FORMALISM_PLANNING_ENVIRONMENT_ACTIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11/algorithm.hpp>
#include <variant>
#include <urd/elements/view.hpp>

// The actions of a domain and of a ground task are listed per kind and environment (Action<T, E>, DurativeAction<T, E>)
// beside their ActionVariants (what bindings and labels name); these visit the lists and read what a variant is.

namespace tyr::formalism
{

/// Calls `f(action)` for each action of `domain`, of every environment.
template<typename F>
void for_each_action(DomainView domain, F&& f)
{
    boost::mp11::mp_for_each<EnvironmentTags>(
        [&]<EnvironmentTag E>(E /*environment*/)
        {
            for (const auto action : domain.template actions<E>())
                f(action);
        });
}

/// Calls `f(durative_action)` for each durative action of `domain`, of every environment.
template<typename F>
void for_each_durative_action(DomainView domain, F&& f)
{
    boost::mp11::mp_for_each<EnvironmentTags>(
        [&]<EnvironmentTag E>(E /*environment*/)
        {
            for (const auto durative_action : domain.template durative_actions<E>())
                f(durative_action);
        });
}

/// Whether `domain` has a durative action, of any environment.
inline bool has_durative_actions(DomainView domain)
{
    auto any = false;
    for_each_durative_action(domain, [&](auto /*durative_action*/) { any = true; });
    return any;
}

/// Calls `f(action)` for each ground action of `task`, of every environment.
template<typename F>
void for_each_ground_action(TaskView<GroundTag> task, F&& f)
{
    boost::mp11::mp_for_each<EnvironmentTags>(
        [&]<EnvironmentTag E>(E /*environment*/)
        {
            for (const auto action : task.template ground_actions<E>())
                f(action);
        });
}

/// Calls `f(durative_action)` for each ground durative action of `task`, of every environment.
template<typename F>
void for_each_ground_durative_action(TaskView<GroundTag> task, F&& f)
{
    boost::mp11::mp_for_each<EnvironmentTags>(
        [&]<EnvironmentTag E>(E /*environment*/)
        {
            for (const auto durative_action : task.template ground_durative_actions<E>())
                f(durative_action);
        });
}

/// Whether R is a probabilistic effect's record (a choice with probabilities; a oneof has none).
template<typename R>
inline constexpr bool is_probabilistic_effect_record = false;

template<TaskKind T, ChanceEnvironment E>
inline constexpr bool is_probabilistic_effect_record<ProbabilisticEffect<T, E>> = true;

/// Whether R (an action's or a durative action's record) holds choices of nature: one of an environment where nature
/// acts.
template<typename R>
inline constexpr bool has_nature_choices = false;

template<TaskKind T, NatureEnvironment E>
inline constexpr bool has_nature_choices<Action<T, E>> = true;

template<TaskKind T, NatureEnvironment E>
inline constexpr bool has_nature_choices<DurativeAction<T, E>> = true;

/// Whether R is a durative action's record.
template<typename R>
inline constexpr bool is_durative_action_record = false;

template<TaskKind T, EnvironmentTag E>
inline constexpr bool is_durative_action_record<DurativeAction<T, E>> = true;

/// The instantaneous action of what `action` is: itself, or a durative action's start.
template<typename V>
auto instantaneous_of(V action)
{
    if constexpr (is_durative_action_record<typename urd::view_kind<V>::type>)
        return action.start();
    else
        return action;
}

/// Whether a transition by `action` starts a durative action (rather than applying an action).
template<TaskKind T>
bool is_durative(ActionVariantView<T> action)
{ return std::visit([]<typename V>(V /*concrete*/) { return is_durative_action_record<typename urd::view_kind<V>::type>; }, action.variant()); }

/// The precondition of what `action` is (a durative action's at its start).
template<TaskKind T>
ConjunctiveConditionView<T> condition_of(ActionVariantView<T> action)
{ return std::visit([](auto concrete) { return instantaneous_of(concrete).condition(); }, action.variant()); }


/// The name of the lifted action `action` is (a durative action's: its start's).
inline auto name_of(ActionVariantView<LiftedTag> action)
{ return std::visit([](auto concrete) { return instantaneous_of(concrete).name(); }, action.variant()); }

/// The parameters of the lifted action `action` is (a durative action's: its start's).
inline auto variables_of(ActionVariantView<LiftedTag> action)
{ return std::visit([](auto concrete) { return instantaneous_of(concrete).variables(); }, action.variant()); }

/// The binding of the ground action `action` is (a durative action's: its start's).
inline auto row_of(ActionVariantView<GroundTag> action)
{ return std::visit([](auto concrete) { return instantaneous_of(concrete).row(); }, action.variant()); }

/// The conditional effects of what `action` is (a durative action's at its start).
template<TaskKind T>
ConditionalEffectListView<T> effects_of(ActionVariantView<T> action)
{ return std::visit([](auto concrete) { return instantaneous_of(concrete).effects(); }, action.variant()); }



}

#endif
