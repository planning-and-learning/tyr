// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_PROGRAMS_LIFTED_MAP_ACTION_HPP_
#define TYR_SRC_PLANNING_PROGRAMS_LIFTED_MAP_ACTION_HPP_

#include "tyr/formalism/planning/effect_binder.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/planning/programs/mapping.hpp"

#include <ranges>
#include <urd/elements/view.hpp>
#include <utility>
#include <variant>

namespace tyr::planning
{

/// Records in `mapped` an action's or outcome's own effects, each with variables or a condition with its rule
/// `rule_of(effect)`.
template<typename RuleOf, typename Mapped>
void map_own_effects(formalism::ConditionalEffectListView<LiftedTag> effects, RuleOf& rule_of, Mapped& mapped)
{
    for (const auto effect : effects)
    {
        if (effect.is_unconditional())
            mapped.unconditional.push_back(effect);
        else
            mapped.conditional.push_back(MappingConditionalEffect { effect, rule_of(effect) });
    }
}

template<NatureEnvironment E, typename RuleOf>
void map_effects(formalism::OutcomeView<LiftedTag, E> outcome, RuleOf& rule_of, MappingOutcome& mapped);

/// Records in `mapped` the choices of an action or outcome of environment E, nested as they nest.
template<NatureEnvironment E, std::ranges::input_range Choices, typename RuleOf, typename Mapped>
void map_choices(Choices choices, RuleOf& rule_of, Mapped& mapped)
{
    for (const auto nature : choices)
        urd::visit_view(nature,
                        [&]<typename Choice>(Choice choice)
                        {
                            auto outcomes = urd::Store<urd::sequence<MappingOutcome>> {};
                            for (const auto outcome : choice.outcomes())
                                map_effects(outcome, rule_of, outcomes.emplace_back());
                            const auto arity = formalism::binding_arity(choice);
                            if constexpr (formalism::is_probabilistic_effect_record<urd::view_kind_t<Choice>>)
                            {
                                auto probabilistic = MappingProbabilistic { choice.condition(), arity, std::move(outcomes), {} };
                                for (const auto probability : choice.probabilities())
                                    probabilistic.probabilities.push_back(probability);
                                mapped.choices.emplace_back(std::move(probabilistic));
                            }
                            else
                                mapped.choices.emplace_back(MappingOneOf { choice.condition(), arity, std::move(outcomes) });
                        });
}

/// Records in `mapped` what an action (or a durative action's start or end) of environment E applies.
template<EnvironmentTag E, typename RuleOf>
void map_effects(formalism::ActionView<LiftedTag, E> action, RuleOf& rule_of, MappingAction& mapped)
{
    map_own_effects(action.effects(), rule_of, mapped);
    if constexpr (NatureEnvironment<E>)
        map_choices<E>(action.choices(), rule_of, mapped);
}

/// Records in `mapped` what an outcome of a choice of environment E applies.
template<NatureEnvironment E, typename RuleOf>
void map_effects(formalism::OutcomeView<LiftedTag, E> outcome, RuleOf& rule_of, MappingOutcome& mapped)
{
    map_own_effects(outcome.effects(), rule_of, mapped);
    map_choices<E>(outcome.choices(), rule_of, mapped);
}

template<EnvironmentTag E, typename RuleOf>
std::variant<MappingAction, MappingDurativeAction> map_action(formalism::ActionView<LiftedTag, E> action, RuleOf& rule_of)
{
    auto mapped = MappingAction {};
    map_effects(action, rule_of, mapped);
    return mapped;
}

template<EnvironmentTag E, typename RuleOf>
std::variant<MappingAction, MappingDurativeAction> map_action(formalism::DurativeActionView<LiftedTag, E> action, RuleOf& rule_of)
{
    auto mapped = MappingDurativeAction {};
    map_effects(action.start(), rule_of, mapped.start);
    map_effects(action.end(), rule_of, mapped.end);
    for (const auto timed : action.timed_effects())
        mapped.timed_effects.push_back(
            MappingTimedEffect { timed.start_condition(), timed.over_all_condition(), MappingConditionalEffect { timed.effect(), rule_of(timed.effect()) } });
    return mapped;
}

}

#endif
