// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ENVIRONMENT_ACTIONS_HPP_
#define TYR_FORMALISM_PLANNING_ENVIRONMENT_ACTIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"

#include <boost/mp11/algorithm.hpp>
#include <concepts>
#include <urd/elements/view_decl.hpp>
#include <variant>

// The actions of a domain and of a ground task are listed per kind and environment (Action<T, E>, DurativeAction<T, E>)
// beside their ActionVariants (what bindings and labels name); these tell the records apart, visit the lists and read
// what a variant is. They need no view's definition (each is read where it is used), so that the views include them.

namespace tyr::formalism
{

/// Whether R is an instantaneous action's record (an Action of some environment).
template<typename R>
inline constexpr bool is_instantaneous_action_record = false;

template<TaskKind T, EnvironmentTag E>
inline constexpr bool is_instantaneous_action_record<Action<T, E>> = true;

/// Whether R is a durative action's record.
template<typename R>
inline constexpr bool is_durative_action_record = false;

template<TaskKind T, EnvironmentTag E>
inline constexpr bool is_durative_action_record<DurativeAction<T, E>> = true;

/// Whether V views an instantaneous action's record.
template<typename V>
concept InstantaneousActionRecordView = is_instantaneous_action_record<typename urd::view_kind<V>::type>;

/// Whether V views a durative action's record.
template<typename V>
concept DurativeActionRecordView = is_durative_action_record<typename urd::view_kind<V>::type>;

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

/// The instantaneous action of an action: itself.
template<TaskKind T, EnvironmentTag E>
ActionView<T, E> instantaneous_of(ActionView<T, E> action)
{ return action; }

/// The instantaneous action of a durative action: its start (what a start transition applies).
template<TaskKind T, EnvironmentTag E>
ActionView<T, E> instantaneous_of(DurativeActionView<T, E> durative_action)
{ return durative_action.start(); }

/// `f` of the instantaneous action of what `action` reads, in whichever form a view reads it (an interned view, a child
/// view of a builder's member, a builder's view): itself.
template<InstantaneousActionRecordView V, typename F>
decltype(auto) visit_instantaneous(const V& action, F f)
{ return f(action); }

/// `f` of the instantaneous action of the durative action `action` reads (in whichever form): its start.
template<DurativeActionRecordView V, typename F>
decltype(auto) visit_instantaneous(const V& action, F f)
{ return visit_instantaneous(action.start(), f); }

/// Calls `f(action)` for each action of `domain` (a DomainView), of every environment.
template<typename Domain, typename F>
void for_each_action(Domain domain, F f)
{
    boost::mp11::mp_for_each<EnvironmentTags>(
        [&]<EnvironmentTag E>(E /*environment*/)
        {
            for (const auto action : domain.template actions<E>())
                f(action);
        });
}

/// Calls `f(durative_action)` for each durative action of `domain` (a DomainView), of every environment.
template<typename Domain, typename F>
void for_each_durative_action(Domain domain, F f)
{
    boost::mp11::mp_for_each<EnvironmentTags>(
        [&]<EnvironmentTag E>(E /*environment*/)
        {
            for (const auto durative_action : domain.template durative_actions<E>())
                f(durative_action);
        });
}

/// Whether `domain` (a DomainView) has a durative action, of any environment.
template<typename Domain>
bool has_durative_actions(Domain domain)
{
    auto any = false;
    for_each_durative_action(domain, [&](auto /*durative_action*/) { any = true; });
    return any;
}

/// Calls `f(action)` for each ground action of `task` (a ground TaskView), of every environment.
template<typename Task, typename F>
void for_each_ground_action(Task task, F f)
{
    boost::mp11::mp_for_each<EnvironmentTags>(
        [&]<EnvironmentTag E>(E /*environment*/)
        {
            for (const auto action : task.template ground_actions<E>())
                f(action);
        });
}

/// Calls `f(durative_action)` for each ground durative action of `task` (a ground TaskView), of every environment.
template<typename Task, typename F>
void for_each_ground_durative_action(Task task, F f)
{
    boost::mp11::mp_for_each<EnvironmentTags>(
        [&]<EnvironmentTag E>(E /*environment*/)
        {
            for (const auto durative_action : task.template ground_durative_actions<E>())
                f(durative_action);
        });
}

/// Whether a transition by `action` starts a durative action (rather than applying an action).
template<TaskKind T>
bool is_durative(ActionVariantView<T> action)
{
    return std::visit([]<typename V>(V /*concrete*/) { return DurativeActionRecordView<V>; }, action.variant());
}

/// The precondition of what `action` is (a durative action's at its start).
template<TaskKind T>
ConjunctiveConditionView<T> condition_of(ActionVariantView<T> action)
{
    return std::visit([](auto concrete) { return instantaneous_of(concrete).condition(); }, action.variant());
}

/// The conditional effects of what `action` is (a durative action's at its start).
template<TaskKind T>
ConditionalEffectListView<T> effects_of(ActionVariantView<T> action)
{
    return std::visit([](auto concrete) { return instantaneous_of(concrete).effects(); }, action.variant());
}

/// The parameters of the lifted action `action` is (a durative action's: its start's).
template<TaskKind T>
    requires std::same_as<T, LiftedTag>
auto variables_of(ActionVariantView<T> action)
{
    return std::visit([](auto concrete) { return instantaneous_of(concrete).variables(); }, action.variant());
}

/// The binding of the ground action `action` is (a durative action's: its start's).
template<TaskKind T>
    requires std::same_as<T, GroundTag>
auto row_of(ActionVariantView<T> action)
{
    return std::visit([](auto concrete) { return instantaneous_of(concrete).row(); }, action.variant());
}

}

#endif
