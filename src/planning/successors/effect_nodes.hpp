// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_EFFECT_NODES_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_EFFECT_NODES_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/effect_binder.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/timed_effect_view.hpp"
#include "tyr/planning/programs/mapping.hpp"
#include "tyr/planning/successors/firing.hpp"

#include <cstddef>
#include <span>
#include <urd/elements/view.hpp>
#include <variant>

/// The nodes the transitions walk: a ground walk the formalism's (an action or a durative action's start or end, an
/// outcome, a choice), a lifted one those of the action program's mapping, which are in the formalism's order and hold the
/// rules of the bindings in which their effects fire. Each walk takes one node and reads it through the functions here.
namespace tyr::planning
{

/// The mapping of an action's own effects and choices (a durative action's start's), of a durative action, and of its end.
inline const MappingAction& instantaneous_mapping(const MappingActionVariant& mapping)  // NOLINT(bugprone-return-const-ref-from-parameter)
{
    if (const auto* action = std::get_if<MappingAction>(&mapping.action))
        return *action;
    return std::get<MappingDurativeAction>(mapping.action).start;
}

inline const MappingDurativeAction& durative_mapping(const MappingActionVariant& mapping)  // NOLINT(bugprone-return-const-ref-from-parameter)
{ return std::get<MappingDurativeAction>(mapping.action); }

/// The effects of a node: a ground one's conditional effects, a lifted one's (MappedEffects).
template<typename Node>
auto node_effects(Node node)
{ return node.effects(); }

inline MappedEffects node_effects(const MappingAction& node) { return MappedEffects { node.unconditional, node.conditional }; }

inline MappedEffects node_effects(const MappingOutcome& node) { return MappedEffects { node.unconditional, node.conditional }; }

/// The timed effects of a durative action node.
template<typename Node>
auto timed_effects_of(Node node)
{ return node.timed_effects(); }

inline std::span<const MappingTimedEffect> timed_effects_of(const MappingDurativeAction& node) { return node.timed_effects; }

/// Calls `f(choice)` with each choice of a node (none for a deterministic action).
template<typename Node, typename F>
void for_each_choice(Node node, F&& f)  // NOLINT(cppcoreguidelines-missing-std-forward)
{
    if constexpr (requires { node.choices(); })
        for (const auto choice : node.choices())
            urd::visit_view(choice, f);
}

template<typename F>
void for_each_choice(const MappingAction& node, F&& f)  // NOLINT(cppcoreguidelines-missing-std-forward)
{
    for (const auto& choice : node.choices)
        std::visit(f, choice);
}

template<typename F>
void for_each_choice(const MappingOutcome& node, F&& f)  // NOLINT(cppcoreguidelines-missing-std-forward)
{
    for (const auto& choice : node.choices)
        std::visit(f, choice);
}

/// The outcomes of a choice, the number of its variables, and a probabilistic one's probabilities.
template<typename Choice>
auto outcomes_of(Choice choice)
{ return choice.outcomes(); }

inline std::span<const MappingOutcome> outcomes_of(const MappingOneOf& choice) { return choice.outcomes; }

inline std::span<const MappingOutcome> outcomes_of(const MappingProbabilistic& choice) { return choice.outcomes; }

template<typename Choice>
std::size_t choice_arity(Choice choice)
{ return formalism::binding_arity(choice); }

inline std::size_t choice_arity(const MappingOneOf& choice) { return choice.arity; }

inline std::size_t choice_arity(const MappingProbabilistic& choice) { return choice.arity; }

template<typename Choice>
    requires formalism::is_probabilistic_effect_record<urd::view_kind_t<Choice>>
auto probabilities_of(Choice choice)
{ return choice.probabilities(); }

inline std::span<const ygg::float_t> probabilities_of(const MappingProbabilistic& choice) { return choice.probabilities; }

/// The effect node of a timed effect: its effect's.
inline formalism::ConditionalEffectView<GroundTag> node_of(formalism::TimedEffectView<GroundTag> effect) { return effect.effect(); }

inline const MappingConditionalEffect& node_of(const MappingTimedEffect& effect)  // NOLINT(bugprone-return-const-ref-from-parameter)
{ return effect.effect; }

/// Calls `fires(effect)` for each effect of `effects` that fires with its binding, and `query(node)` for each effect node
/// whose bindings in which it fires are to be found: a ground effect's (its condition is checked), a lifted one's with a
/// rule, a timed effect's (its start enabled it).
template<typename Fires, typename Query>
void for_each_node(formalism::ConditionalEffectListView<GroundTag> effects, const Fires& /*fires*/, const Query& query)
{
    for (const auto effect : effects)
        query(effect);
}

template<typename Fires, typename Query>
void for_each_node(MappedEffects effects, const Fires& fires, const Query& query)
{
    for (const auto effect : effects.unconditional)
        fires(effect);
    for (const auto& node : effects.conditional)
        query(node);
}

template<typename Fires, typename Query>
void for_each_node(formalism::TimedEffectListView<GroundTag> effects, const Fires& /*fires*/, const Query& query)
{
    for (const auto timed : effects)
        query(timed.effect());
}

template<typename Fires, typename Query>
void for_each_node(std::span<const MappingTimedEffect> effects, const Fires& /*fires*/, const Query& query)
{
    for (const auto& timed : effects)
        query(timed.effect);
}

/// for_each_node over each effect a node (an instantaneous action, or an outcome of a choice) may apply: its own, then
/// those of every outcome of its choices, nested ones too.
template<typename Node, typename Fires, typename Query>
void for_each_effect_node(const Node& node, const Fires& fires, const Query& query)
{
    for_each_node(node_effects(node), fires, query);
    for_each_choice(node,
                    [&](const auto& choice)
                    {
                        for (const auto& outcome : outcomes_of(choice))
                            for_each_effect_node(outcome, fires, query);
                    });
}

}

#endif
