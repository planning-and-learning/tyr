// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_GROUNDER_HPP_
#define TYR_FORMALISM_PLANNING_GROUNDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounder.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/grounder_decl.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/compat/function_ref.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <type_traits>
#include <urd/elements/children.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_view.hpp>

/// `ground` of planning's records: facts and conditions as FDR facts, effects, actions and axioms (the shared records'
/// in formalism/grounder.hpp).
namespace tyr::formalism
{

/// Whether F grounds a lifted condition in its grounding context's binding: its ground condition, none where it prunes it.
template<typename F>
concept ConditionGrounder = std::invocable<F&, ConjunctiveConditionView<LiftedTag>>
                            && std::same_as<std::invoke_result_t<F&, ConjunctiveConditionView<LiftedTag>>, std::optional<ConjunctiveConditionView<GroundTag>>>;

/// Whether F grounds a lifted conditional effect in its grounding context's binding: its ground effect, none where it
/// prunes it.
template<typename F>
concept EffectGrounder = std::invocable<F&, ConditionalEffectView<LiftedTag>>
                         && std::same_as<std::invoke_result_t<F&, ConditionalEffectView<LiftedTag>>, std::optional<ConditionalEffectView<GroundTag>>>;

/// Whether F enumerates the bindings of a lifted conditional effect: `f(effect, callback)` puts each completed binding
/// into its grounding context's binding and calls `callback`.
template<typename F>
concept EffectBindingEnumerator = std::invocable<F&, ConditionalEffectView<LiftedTag>, boost::compat::function_ref<void()>>;

/// Whether R is the choices of nature of an action or outcome of environment E, lifted: each a view of its oneof, of its
/// probabilistic effect, or (general) a variant of either.
template<typename R, typename E>
concept LiftedChoiceRange =
    std::ranges::input_range<R>
    && (std::same_as<std::ranges::range_value_t<R>, OneOfEffectView<LiftedTag, E>>
        || std::same_as<std::ranges::range_value_t<R>, ProbabilisticEffectView<LiftedTag, E>>
        || std::same_as<std::ranges::range_value_t<R>, std::variant<OneOfEffectView<LiftedTag, E>, ProbabilisticEffectView<LiftedTag, E>>>);

/// The ground choices of an action or outcome builder of environment E, as grounding fills them.
template<NatureEnvironment E>
using GroundChoices = urd::Store<urd::sequence<ChoiceChild<GroundTag, E, Repository>>>;

/**
 * ground
 */

urd::data<FDRFact<FluentTag>> ground(AtomView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

urd::data<FDRFact<FluentTag>> ground(LiteralView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

std::pair<ConjunctiveConditionView<GroundTag>, bool>
ground(ConjunctiveConditionView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

std::pair<ConjunctiveEffectView<GroundTag>, bool>
ground(ConjunctiveEffectView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

std::pair<ConditionalEffectView<GroundTag>, bool>
ground(ConditionalEffectView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr);

std::pair<ActionRowView, bool> ground(ActionVariantView<LiftedTag> action, GroundingContext<Builder, Repository>& context);

/// Grounds the action binding in the context (of `element`, the action or durative action its variant is) with its
/// effects grounded for each completed binding that `for_each_effect_binding(effect, callback)` puts into the context's
/// binding before calling `callback`: the Action<GroundTag, E> or DurativeAction<GroundTag, E> of its environment,
/// interned as an ActionVariant.
template<EffectBindingEnumerator ForEachEffectBinding>
std::pair<ActionVariantView<GroundTag>, bool>
ground(ActionVariantView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr, ForEachEffectBinding for_each_effect_binding);

std::pair<AxiomRowView, bool> ground(AxiomView<LiftedTag> axiom, GroundingContext<Builder, Repository>& context);

std::pair<AxiomView<GroundTag>, bool>
ground(AxiomView<LiftedTag> element, GroundingContext<Builder, Repository>& context, GrounderCacheEntry<Axiom<LiftedTag>>& cache, FDRContext& fdr);

namespace detail
{
/// Calls `f(effect)` for each flat conditional effect of the outcome and of the outcomes of its nested choices.
template<NatureEnvironment E, std::invocable<ConditionalEffectView<LiftedTag>> F>
void for_each_outcome_effect(OutcomeView<LiftedTag, E> outcome, F& f)
{
    for (const auto effect : outcome.effects())
        f(effect);
    for (const auto choice : outcome.choices())
        urd::visit_view(choice,
                        [&](auto nested_choice)
                        {
                            for (const auto nested : nested_choice.outcomes())
                                for_each_outcome_effect(nested, f);
                        });
}

/// Grounds `choices` (an action's, or an outcome's) for the bindings that extend `enclosing` (the action binding followed by
/// the objects of the enclosing choices' variables), as `ground_choices` says, appending each ground choice to `out`. The
/// context's binding holds `enclosing` before and after. E: the environment of the action the choices are of.
template<NatureEnvironment E,
         LiftedChoiceRange<E> Choices,
         EffectBindingEnumerator ForEachEffectBinding,
         ConditionGrounder GroundCondition,
         EffectGrounder GroundEffect>
void ground_nested_choices(Choices choices,
                           const urd::Store<urd::sequence<urd::index<Object>>>& enclosing,
                           std::size_t action_arity,
                           GroundingContext<Builder, Repository>& context,
                           ForEachEffectBinding& for_each_effect_binding,
                           GroundCondition& ground_condition,
                           GroundEffect& ground_effect,
                           GroundChoices<E>& out)
{
    using ChoiceBinding = urd::Store<urd::sequence<urd::index<Object>>>;
    using OutcomeEffects = urd::Store<urd::sequence<urd::Store<urd::sequence<ConditionalEffectView<GroundTag>>>>>;

    auto& binding = context.binding();
    const auto set_binding = [&](const ChoiceBinding& objects)
    {
        binding.clear();
        for (const auto object : objects)
            binding.push_back(object);
    };
    // Effect bindings are enumerated per action binding; those of other enclosing bindings are skipped.
    const auto extends_enclosing = [&]
    {
        for (std::size_t i = action_arity; i < enclosing.size(); ++i)
            if (binding[i] != enclosing[i])
                return false;
        return true;
    };
    const auto action_binding = ChoiceBinding(enclosing.begin(), enclosing.begin() + static_cast<std::ptrdiff_t>(action_arity));

    for (const auto element : choices)
        // Shape: the choice's (OneOfEffect, ProbabilisticEffect), grounded as Shape<GroundTag, E>.
        urd::visit_view(element,
                        [&]<template<typename, typename> class Shape, typename C, typename K>(urd::index_view<Shape<LiftedTag, E>, C, K> choice)
                        {
                            const auto choice_arity = action_arity + choice.arity();
                            const auto outcomes = choice.outcomes();

                            // The ground effects of each outcome per choice binding, in the order of the bindings' objects: a choice binding
                            // is drawn where an effect of its outcomes (or of their nested choices) fires.
                            auto groups = urd::Store<urd::map<ChoiceBinding, OutcomeEffects>, urd::sorted> {};
                            const auto group = [&]() -> OutcomeEffects&
                            {
                                auto prefix = ChoiceBinding();
                                for (std::size_t i = 0; i < choice_arity; ++i)
                                    prefix.push_back(binding[i]);
                                return groups.try_emplace(std::move(prefix), outcomes.size()).first->second;
                            };
                            for (std::size_t o = 0; o < outcomes.size(); ++o)
                            {
                                const auto outcome = outcomes[static_cast<std::ptrdiff_t>(o)];
                                for (const auto effect : outcome.effects())
                                {
                                    set_binding(action_binding);
                                    for_each_effect_binding(effect,
                                                            [&]
                                                            {
                                                                if (!extends_enclosing())
                                                                    return;
                                                                const auto ground_effect_or_nullopt = ground_effect(effect);
                                                                if (ground_effect_or_nullopt)
                                                                    group()[o].push_back(*ground_effect_or_nullopt);
                                                            });
                                }
                                auto register_binding = [&](ConditionalEffectView<LiftedTag> effect)
                                {
                                    set_binding(action_binding);
                                    for_each_effect_binding(effect,
                                                            [&]
                                                            {
                                                                if (extends_enclosing())
                                                                    static_cast<void>(group());
                                                            });
                                };
                                for (const auto nested_choice : outcome.choices())
                                    urd::visit_view(nested_choice,
                                                    [&](auto nested)
                                                    {
                                                        for (const auto nested_outcome : nested.outcomes())
                                                            for_each_outcome_effect(nested_outcome, register_binding);
                                                    });
                            }

                            for (const auto& [choice_binding, outcome_effects] : groups)
                            {
                                set_binding(choice_binding);
                                const auto condition_or_nullopt = ground_condition(choice.condition());
                                if (!condition_or_nullopt)
                                    continue;

                                auto ground_choice = checkout<Shape<GroundTag, E>>(context.builder());
                                ground_choice->condition = *condition_or_nullopt;
                                auto changes = false;
                                for (std::size_t o = 0; o < outcomes.size(); ++o)
                                {
                                    auto outcome = checkout<Outcome<GroundTag, E>>(context.builder());
                                    for (const auto effect : outcome_effects[o])
                                        urd::append(outcome->effects, effect);
                                    ground_nested_choices<E>(outcomes[static_cast<std::ptrdiff_t>(o)].choices(),
                                                             choice_binding,
                                                             action_arity,
                                                             context,
                                                             for_each_effect_binding,
                                                             ground_condition,
                                                             ground_effect,
                                                             outcome->choices);
                                    changes = changes || !outcome->effects.empty() || !outcome->choices.empty();
                                    urd::append(ground_choice->outcomes, context.destination().insert(*outcome, context.builder()).first);
                                }
                                if (!changes)
                                    continue;
                                if constexpr (is_probabilistic_effect_record<Shape<LiftedTag, E>>)
                                    for (const auto probability : choice.probabilities())
                                        ground_choice->probabilities.push_back(probability);
                                urd::append(out, Choice<GroundTag, E>(context.destination().insert(*ground_choice, context.builder()).first.index()));
                            }
                        });
    set_binding(enclosing);
}
}  // namespace detail

/// Grounds each of `lifted_choices` (an action's, or its end choices) in the context's binding (the action binding) for each binding of its variables for
/// which an effect of one of its outcomes (or of their nested choices) fires: the prefixes (action and choice variables)
/// of the completed bindings that `for_each_effect_binding(effect, callback)` puts into the context's binding, which holds
/// the action binding when it is called. Nested choices are grounded likewise, for the bindings that extend their
/// enclosing choice's. `ground_condition(condition)` and `ground_effect(effect)` ground in the context's binding and return
/// none for what they prune. A ground choice whose condition is pruned or whose outcomes are all empty changes nothing and
/// is dropped; empty outcomes of the others are kept (nature may pick them). Each ground choice is appended to `choices`
/// (the action builder's).
// ponytail: a nested choice re-enumerates its effects' bindings per enclosing binding (quadratic in nested fan-out); group
// once by the full prefix if nested choices ever get wide.
template<NatureEnvironment E,
         LiftedChoiceRange<E> LiftedChoices,
         EffectBindingEnumerator ForEachEffectBinding,
         ConditionGrounder GroundCondition,
         EffectGrounder GroundEffect>
void ground_choices(LiftedChoices lifted_choices,
                    GroundingContext<Builder, Repository>& context,
                    ForEachEffectBinding for_each_effect_binding,
                    GroundCondition ground_condition,
                    GroundEffect ground_effect,
                    GroundChoices<E>& choices)
{
    const auto& binding = context.binding();
    const auto action_binding = urd::Store<urd::sequence<urd::index<Object>>>(binding.begin(), binding.end());
    detail::ground_nested_choices<E>(lifted_choices,
                                     action_binding,
                                     action_binding.size(),
                                     context,
                                     for_each_effect_binding,
                                     ground_condition,
                                     ground_effect,
                                     choices);
}

/// Grounds `bounds` in the context's binding.
inline void ground_duration_bounds(DurationBoundsView<LiftedTag> bounds,
                                   GroundingContext<Builder, Repository>& context,
                                   urd::builder<DurationBounds<GroundTag>, Repository>& out)
{
    const auto ground_list = [&](auto lifted, auto& ground_list_out)
    {
        for (const auto bound : lifted)
            urd::assign(ground_list_out.emplace_back(), ground(bound, context));
    };
    ground_list(bounds.min(), out.min);
    ground_list(bounds.strict_min(), out.strict_min);
    ground_list(bounds.max(), out.max);
    ground_list(bounds.strict_max(), out.strict_max);
}

/// Grounds the durative action of the action binding in the context's binding, its start and end the ground actions
/// `start` and `end`: its duration's bounds, its over-all condition with `ground_condition`, and its timed effects with
/// `ground_effect` for each completed binding `for_each_effect_binding` puts into the context's binding (a timed effect
/// dropped where one of its parts is pruned). None where the over-all condition is pruned (the action can never end).
template<EnvironmentTag E, EffectBindingEnumerator ForEachEffectBinding, ConditionGrounder GroundCondition, EffectGrounder GroundEffect>
std::optional<DurativeActionView<GroundTag, E>> ground_durative_action(DurativeActionView<LiftedTag, E> element,
                                                                       ActionView<GroundTag, E> start,
                                                                       ActionView<GroundTag, E> end,
                                                                       GroundingContext<Builder, Repository>& context,
                                                                       ForEachEffectBinding for_each_effect_binding,
                                                                       GroundCondition ground_condition,
                                                                       GroundEffect ground_effect)
{
    const auto over_all = ground_condition(element.over_all());
    if (!over_all)
        return std::nullopt;

    auto part = checkout<DurativeAction<GroundTag, E>>(context.builder());
    part->start = start;
    part->end = end;
    ground_duration_bounds(element.start_bounds(), context, part->start_bounds);
    ground_duration_bounds(element.end_bounds(), context, part->end_bounds);
    part->over_all = *over_all;
    for (const auto timed : element.timed_effects())
        for_each_effect_binding(timed.effect(),
                                [&]
                                {
                                    const auto start_condition = ground_condition(timed.start_condition());
                                    const auto over_all_condition = ground_condition(timed.over_all_condition());
                                    const auto effect = ground_effect(timed.effect());
                                    if (start_condition && over_all_condition && effect)
                                        urd::append(part->timed_effects,
                                                    urd::data<TimedEffect<GroundTag>>(start_condition->index(), over_all_condition->index(), effect->index()));
                                });
    return context.destination().insert(*part, context.builder()).first;
}

/// Grounds the action `element` of environment E (the action of `binding`, the action binding in the context) as
/// ground(ActionVariantView) says: its Action<GroundTag, E>.
template<EnvironmentTag E, EffectBindingEnumerator ForEachEffectBinding>
ActionView<GroundTag, E> ground_action(ActionView<LiftedTag, E> element,
                                       ActionRowView binding,
                                       GroundingContext<Builder, Repository>& context,
                                       FDRContext& fdr,
                                       ForEachEffectBinding& for_each_effect_binding)
{
    auto action = checkout<Action<GroundTag, E>>(context.builder());

    action->row = binding.index();
    action->condition = ground(element.condition(), context, fdr).first;

    for (const auto cond_effect : element.effects())
        for_each_effect_binding(cond_effect, [&] { action->effects.push_back(ground(cond_effect, context, fdr).first); });
    if constexpr (NatureEnvironment<E>)
    {
        const auto ground_condition = [&](ConjunctiveConditionView<LiftedTag> condition) { return std::optional(ground(condition, context, fdr).first); };
        const auto ground_effect = [&](ConditionalEffectView<LiftedTag> effect) { return std::optional(ground(effect, context, fdr).first); };
        ground_choices<E>(element.choices(), context, for_each_effect_binding, ground_condition, ground_effect, action->choices);
    }

    return context.destination().insert(*action, context.builder()).first;
}

/// Grounds the durative action `element` of environment E (the action of `binding`): its start and end, then the rest;
/// unpruned, its conditions always ground.
template<EnvironmentTag E, EffectBindingEnumerator ForEachEffectBinding>
DurativeActionView<GroundTag, E> ground_action(DurativeActionView<LiftedTag, E> element,
                                               ActionRowView binding,
                                               GroundingContext<Builder, Repository>& context,
                                               FDRContext& fdr,
                                               ForEachEffectBinding& for_each_effect_binding)
{
    const auto start = ground_action(element.start(), binding, context, fdr, for_each_effect_binding);
    const auto end = ground_action(element.end(), binding, context, fdr, for_each_effect_binding);
    const auto ground_condition = [&](ConjunctiveConditionView<LiftedTag> condition) { return std::optional(ground(condition, context, fdr).first); };
    const auto ground_effect = [&](ConditionalEffectView<LiftedTag> effect) { return std::optional(ground(effect, context, fdr).first); };
    return *ground_durative_action(element, start, end, context, for_each_effect_binding, ground_condition, ground_effect);
}

template<EffectBindingEnumerator ForEachEffectBinding>
std::pair<ActionVariantView<GroundTag>, bool>
ground(ActionVariantView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr, ForEachEffectBinding for_each_effect_binding)
{
    const auto binding = ground(element, context).first;

    auto variant = checkout<ActionVariant<GroundTag>>(context.builder());
    std::visit([&](auto action) { variant->variant = ground_action(action, binding, context, fdr, for_each_effect_binding).index(); }, element.variant());

    return context.destination().insert(*variant, context.builder());
}

}

#endif
