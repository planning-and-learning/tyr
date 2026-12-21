// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_PROGRAMS_MAPPING_HPP_
#define TYR_PLANNING_PROGRAMS_MAPPING_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/timed_effect_view.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <cstddef>
#include <urd/repr/maps/ordered_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>

/// The rules of an action program for the actions they are translated from, nested as the actions nest: an action's
/// conditional effects and choices, a choice's outcomes, a durative action's start, end and timed effects.
namespace tyr::planning
{
/// A conditional effect with variables or a condition, and the rule whose bindings, extending an action binding, are those
/// of its variables in which it fires (queried per binding, never evaluated by the program).
struct MappingConditionalEffect
{
    formalism::ConditionalEffectView<LiftedTag> effect;
    formalism::RuleView<LiftedTag> rule;
};

/// A timed effect of a durative action: its start and over-all conditions, and its conditional effect's node, which has a
/// rule even if unconditional (the timed effect fires where its start enabled it, not with its action).
struct MappingTimedEffect
{
    formalism::ConjunctiveConditionView<LiftedTag> start_condition;
    formalism::ConjunctiveConditionView<LiftedTag> over_all_condition;
    MappingConditionalEffect effect;
};

/// An outcome of a choice: its unconditional effects (they fire with the outcome), its other conditional effects and its
/// choices, each in their order.
struct MappingOutcome;

/// A oneof: its condition, the number of its variables and its outcomes, in their order.
struct MappingOneOf
{
    formalism::ConjunctiveConditionView<LiftedTag> condition;
    std::size_t arity = 0;
    urd::Store<urd::sequence<MappingOutcome>> outcomes;
};

/// A probabilistic effect: its condition, the number of its variables, its outcomes and their probabilities, in their order.
struct MappingProbabilistic
{
    formalism::ConjunctiveConditionView<LiftedTag> condition;
    std::size_t arity = 0;
    urd::Store<urd::sequence<MappingOutcome>> outcomes;
    urd::Store<urd::sequence<ygg::float_t>> probabilities;
};

/// A choice of nature.
using MappingChoice = std::variant<MappingOneOf, MappingProbabilistic>;

struct MappingOutcome
{
    urd::Store<urd::sequence<formalism::ConditionalEffectView<LiftedTag>>> unconditional;
    urd::Store<urd::sequence<MappingConditionalEffect>> conditional;
    urd::Store<urd::sequence<MappingChoice>> choices;
};

/// An instantaneous action (an action, or a durative action's start or end): its unconditional effects (they fire with
/// its binding), its other conditional effects and its choices, each in their order.
struct MappingAction
{
    urd::Store<urd::sequence<formalism::ConditionalEffectView<LiftedTag>>> unconditional;
    urd::Store<urd::sequence<MappingConditionalEffect>> conditional;
    urd::Store<urd::sequence<MappingChoice>> choices;
};

/// A durative action: its start, its end, and its timed effects, in their order.
struct MappingDurativeAction
{
    MappingAction start;
    MappingAction end;
    urd::Store<urd::sequence<MappingTimedEffect>> timed_effects;
};

/// An action of the program: the predicate of its applicability atoms (its bindings where it is applicable), the rule
/// that derives them, and the action, instantaneous or durative.
struct MappingActionVariant
{
    formalism::PredicateView<formalism::DerivedTag> applicability;
    formalism::RuleView<LiftedTag> rule;
    std::variant<MappingAction, MappingDurativeAction> action;
};

/// The actions of a program (action and ground task programs), in the order of their rules.
using MappingActions = urd::Store<urd::map<formalism::ActionVariantView<LiftedTag>, MappingActionVariant>, urd::insertion_ordered>;

}

#endif
