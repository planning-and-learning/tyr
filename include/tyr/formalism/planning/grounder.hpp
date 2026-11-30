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
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/grounder_decl.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <cstddef>
#include <iterator>
#include <map>
#include <optional>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/view.hpp>
#include <utility>
#include <variant>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_view.hpp>

/// `ground` of planning's records: facts and conditions as FDR facts, effects, actions and axioms (the shared records'
/// in formalism/grounder.hpp).
namespace tyr::formalism
{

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
template<typename ForEachEffectBinding>
std::pair<ActionVariantView<GroundTag>, bool> ground(ActionVariantView<LiftedTag> element,
                                                     GroundingContext<Builder, Repository>& context,
                                                     FDRContext& fdr,
                                                     ForEachEffectBinding for_each_effect_binding);

std::pair<AxiomRowView, bool> ground(AxiomView<LiftedTag> axiom, GroundingContext<Builder, Repository>& context);

std::pair<AxiomView<GroundTag>, bool>
ground(AxiomView<LiftedTag> element, GroundingContext<Builder, Repository>& context, GrounderCacheEntry<Axiom<LiftedTag>>& cache, FDRContext& fdr);

/**
 * ground
 */

inline urd::data<FDRFact<FluentTag>> ground(AtomView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    const auto fact = fdr.fact(ground(element, context).first);
    return urd::make<FDRFact<FluentTag>>(fact.variable(), fact.value());
}

inline urd::data<FDRFact<FluentTag>> ground(LiteralView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    auto fact = ground(element.atom(), context, fdr);
    if (!element.polarity())
        fact.value = FDRValue::none();

    return fact;
}

inline std::pair<ConjunctiveConditionView<GroundTag>, bool>
ground(ConjunctiveConditionView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    auto conj_cond = checkout<ConjunctiveCondition<GroundTag>>(context.builder());

    for (const auto literal : element.template literals<StaticTag>())
        conj_cond->static_literals.push_back(ground(literal, context).first);
    for (const auto literal : element.template literals<FluentTag>())
    {
        if (literal.polarity())
            conj_cond->positive_facts.emplace_back() = ground(literal.atom(), context, fdr);
        else
            conj_cond->negative_facts.emplace_back() = ground(literal.atom(), context, fdr);
    }
    for (const auto literal : element.template literals<DerivedTag>())
        conj_cond->derived_literals.push_back(ground(literal, context).first);
    for (const auto numeric_constraint : element.numeric_constraints())
        conj_cond->numeric_constraints.push_back(ground(numeric_constraint, context).first);

    return context.destination().insert(*conj_cond, context.builder());
}

inline std::pair<ConjunctiveEffectView<GroundTag>, bool>
ground(ConjunctiveEffectView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    auto conj_eff = checkout<ConjunctiveEffect<GroundTag>>(context.builder());

    for (const auto literal : element.literals())
    {
        const auto new_fact = ground(literal.atom(), context, fdr);
        if (literal.polarity())
            conj_eff->add_facts.emplace_back() = new_fact;
        else
            conj_eff->del_facts.emplace_back() = new_fact;
    }
    for (const auto numeric_effect : element.numeric_effects())
        conj_eff->numeric_effects.push_back(ground(numeric_effect, context).first);
    if (element.auxiliary_numeric_effect().has_value())
        conj_eff->auxiliary_numeric_effect = ground(element.auxiliary_numeric_effect().value(), context).first;

    return context.destination().insert(*conj_eff, context.builder());
}

inline std::pair<ConditionalEffectView<GroundTag>, bool>
ground(ConditionalEffectView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    auto cond_effect = checkout<ConditionalEffect<GroundTag>>(context.builder());

    cond_effect->condition = ground(element.condition(), context, fdr).first;
    cond_effect->effect = ground(element.effect(), context, fdr).first;

    return context.destination().insert(*cond_effect, context.builder());
}

inline std::pair<ActionRowView, bool> ground(ActionVariantView<LiftedTag> action, GroundingContext<Builder, Repository>& context)
{
    auto binding = checkout<ygg::Row<ActionVariant<LiftedTag>>>(context.builder());

    binding->relation = schema_in_destination(action, context);
    for (ygg::uint_t i = 0; i < action.arity(); ++i)
        binding->values.push_back(context.binding()[i].value);

    return context.destination().insert(*binding, context.builder());
}

namespace detail
{
/// Calls `f(effect)` for each flat conditional effect of the outcome and of the outcomes of its nested choices.
template<typename Outcome, typename F>
void for_each_outcome_effect(Outcome outcome, F& f)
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

/// The ground record of a lifted choice of nature: the same shape and environment, ground.
template<typename R>
struct ground_choice_of;

template<OneOfEnvironment E>
struct ground_choice_of<OneOfEffect<LiftedTag, E>>
{
    using type = OneOfEffect<GroundTag, E>;
};

template<ChanceEnvironment E>
struct ground_choice_of<ProbabilisticEffect<LiftedTag, E>>
{
    using type = ProbabilisticEffect<GroundTag, E>;
};


/// Grounds `choices` (an action's, or an outcome's) for the bindings that extend `enclosing` (the action binding followed by
/// the objects of the enclosing choices' variables), as `ground_choices` says, appending each ground choice to `out`. The
/// context's binding holds `enclosing` before and after. E: the environment of the action the choices are of.
template<NatureEnvironment E, typename Choices, typename ForEachEffectBinding, typename GroundCondition, typename GroundEffect, typename Out>
void ground_nested_choices(Choices choices,
                           const std::vector<urd::index<Object>>& enclosing,
                           std::size_t action_arity,
                           GroundingContext<Builder, Repository>& context,
                           ForEachEffectBinding& for_each_effect_binding,
                           GroundCondition& ground_condition,
                           GroundEffect& ground_effect,
                           Out& out)
{
    using ChoiceBinding = std::vector<urd::index<Object>>;
    using OutcomeEffects = std::vector<std::vector<ConditionalEffectView<GroundTag>>>;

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
        urd::visit_view(element, [&](auto choice) {
        using LiftedChoice = typename urd::view_kind<decltype(choice)>::type;
        const auto choice_arity = action_arity + choice.arity();
        const auto outcomes = choice.outcomes();

        // The ground effects of each outcome per choice binding, in the order of the bindings' objects: a choice binding
        // is drawn where an effect of its outcomes (or of their nested choices) fires.
        auto groups = std::map<ChoiceBinding, OutcomeEffects> {};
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

            auto ground_choice = checkout<typename ground_choice_of<LiftedChoice>::type>(context.builder());
            ground_choice->condition = *condition_or_nullopt;
            auto changes = false;
            for (std::size_t o = 0; o < outcomes.size(); ++o)
            {
                auto outcome = checkout<Outcome<GroundTag, E>>(context.builder());
                for (const auto effect : outcome_effects[o])
                    outcome->effects.push_back(effect);
                ground_nested_choices<E>(outcomes[static_cast<std::ptrdiff_t>(o)].choices(),
                                      choice_binding,
                                      action_arity,
                                      context,
                                      for_each_effect_binding,
                                      ground_condition,
                                      ground_effect,
                                      outcome->choices);
                changes = changes || !outcome->effects.empty() || !outcome->choices.empty();
                ground_choice->outcomes.push_back(context.destination().insert(*outcome, context.builder()).first);
            }
            if (!changes)
                continue;
            if constexpr (is_probabilistic_effect_record<LiftedChoice>)
                for (const auto probability : choice.probabilities())
                    ground_choice->probabilities.push_back(probability);
            out.push_back(Choice<GroundTag, E>(context.destination().insert(*ground_choice, context.builder()).first.index()));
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
template<NatureEnvironment E, typename LiftedChoices, typename ForEachEffectBinding, typename GroundCondition, typename GroundEffect, typename Choices>
void ground_choices(LiftedChoices lifted_choices,
                    GroundingContext<Builder, Repository>& context,
                    ForEachEffectBinding for_each_effect_binding,
                    GroundCondition ground_condition,
                    GroundEffect ground_effect,
                    Choices& choices)
{
    const auto& binding = context.binding();
    const auto action_binding = std::vector<urd::index<Object>>(binding.begin(), binding.end());
    detail::ground_nested_choices<E>(lifted_choices,
                                  action_binding,
                                  action_binding.size(),
                                  context,
                                  for_each_effect_binding,
                                  ground_condition,
                                  ground_effect,
                                  choices);
}

/// Grounds the durative action of the action binding in the context's binding, its start the ground action `start`: its
/// duration, its over-all and end conditions with `ground_condition`, its end effects for each completed binding `for_each_effect_binding` puts into the
/// context's binding with `ground_effect`, its end choices (ground_choices), and its timed effects with their start and
/// over-all parts. None if a condition is pruned (the action
/// can never end).
template<EnvironmentTag E, typename ForEachEffectBinding, typename GroundCondition, typename GroundEffect>
std::optional<DurativeActionView<GroundTag, E>> ground_durative_action(DurativeActionView<LiftedTag, E> element,
                                                                   ActionView<GroundTag, E> start,
                                                                GroundingContext<Builder, Repository>& context,
                                                                ForEachEffectBinding for_each_effect_binding,
                                                                GroundCondition ground_condition,
                                                                GroundEffect ground_effect)
{
    const auto over_all = ground_condition(element.over_all());
    const auto end_condition = ground_condition(element.end_condition());
    if (!over_all || !end_condition)
        return std::nullopt;

    auto part = checkout<DurativeAction<GroundTag, E>>(context.builder());
    part->start = start;
    const auto ground_bounds = [&](auto lifted, auto& ground_bounds_out)
    {
        for (const auto bound : lifted)
            ground_bounds_out.emplace_back() = ground(bound, context);
    };
    ground_bounds(element.min_durations(), part->min_durations);
    ground_bounds(element.strict_min_durations(), part->strict_min_durations);
    ground_bounds(element.max_durations(), part->max_durations);
    ground_bounds(element.strict_max_durations(), part->strict_max_durations);
    ground_bounds(element.end_min_durations(), part->end_min_durations);
    ground_bounds(element.end_strict_min_durations(), part->end_strict_min_durations);
    ground_bounds(element.end_max_durations(), part->end_max_durations);
    ground_bounds(element.end_strict_max_durations(), part->end_strict_max_durations);
    part->over_all = *over_all;
    part->end_condition = *end_condition;
    for (const auto effect : element.end_effects())
        for_each_effect_binding(effect,
                                [&]
                                {
                                    if (const auto ground_effect_or_nullopt = ground_effect(effect))
                                        part->end_effects.push_back(*ground_effect_or_nullopt);
                                });
    if constexpr (NatureEnvironment<E>)
        ground_choices<E>(element.end_choices(), context, for_each_effect_binding, ground_condition, ground_effect, part->end_choices);
    // Each timed effect with its start and over-all parts, per completed binding: the three together, none where one is
    // pruned.
    const auto timed_effects = element.timed_effects();
    for (std::ptrdiff_t i = 0; i < std::ssize(timed_effects); ++i)
        for_each_effect_binding(timed_effects[i],
                                [&]
                                {
                                    const auto start = ground_condition(element.timed_effect_start_conditions()[i]);
                                    const auto over_all_part = ground_condition(element.timed_effect_over_all_conditions()[i]);
                                    const auto effect = ground_effect(timed_effects[i]);
                                    if (!start || !over_all_part || !effect)
                                        return;
                                    part->timed_effects.push_back(*effect);
                                    part->timed_effect_start_conditions.push_back(*start);
                                    part->timed_effect_over_all_conditions.push_back(*over_all_part);
                                });
    return context.destination().insert(*part, context.builder()).first;
}

/// Grounds the action `element` of environment E (the action of `binding`, the action binding in the context) as
/// ground(ActionVariantView) says: its Action<GroundTag, E>.
template<EnvironmentTag E, typename ForEachEffectBinding>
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

template<typename ForEachEffectBinding>
std::pair<ActionVariantView<GroundTag>, bool> ground(ActionVariantView<LiftedTag> element,
                                                     GroundingContext<Builder, Repository>& context,
                                                     FDRContext& fdr,
                                                     ForEachEffectBinding for_each_effect_binding)
{
    const auto binding = ground(element, context).first;

    auto variant = checkout<ActionVariant<GroundTag>>(context.builder());
    std::visit(
        [&]<typename V>(V action)
        {
            if constexpr (is_durative_action_record<typename urd::view_kind<V>::type>)
            {
                // Its start, then the rest; unpruned, its conditions always ground.
                const auto start = ground_action(action.start(), binding, context, fdr, for_each_effect_binding);
                const auto ground_condition = [&](ConjunctiveConditionView<LiftedTag> condition) { return std::optional(ground(condition, context, fdr).first); };
                const auto ground_effect = [&](ConditionalEffectView<LiftedTag> effect) { return std::optional(ground(effect, context, fdr).first); };
                variant->variant = ground_durative_action(action, start, context, for_each_effect_binding, ground_condition, ground_effect)->index();
            }
            else
                variant->variant = ground_action(action, binding, context, fdr, for_each_effect_binding).index();
        },
        element.variant());

    return context.destination().insert(*variant, context.builder());
}

inline std::pair<AxiomRowView, bool> ground(AxiomView<LiftedTag> axiom, GroundingContext<Builder, Repository>& context)
{
    auto binding = checkout<ygg::Row<Axiom<LiftedTag>>>(context.builder());

    binding->relation = schema_in_destination(axiom, context);
    for (ygg::uint_t i = 0; i < axiom.body().arity(); ++i)
        binding->values.push_back(context.binding()[i].value);

    return context.destination().insert(*binding, context.builder());
}

inline std::pair<AxiomView<GroundTag>, bool>
ground(AxiomView<LiftedTag> element, GroundingContext<Builder, Repository>& context, GrounderCacheEntry<Axiom<LiftedTag>>& cache, FDRContext& fdr)
{
    const auto binding = ground(element, context).first.index();

    auto& axiom_cache = cache.container;
    if (auto it = axiom_cache.find(binding); it != axiom_cache.end())
        return { urd::resolve(it->second, context.destination()), false };

    auto axiom = checkout<Axiom<GroundTag>>(context.builder());

    axiom->row = binding;
    axiom->body = ground(element.body(), context, fdr).first;
    axiom->head = ground(element.head(), context).first;

    const auto result = context.destination().insert(*axiom, context.builder());

    axiom_cache.emplace(binding, result.first.index());

    return result;
}

}

#endif
