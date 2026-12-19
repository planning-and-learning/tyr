// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_EFFECT_BINDER_HPP_
#define TYR_FORMALISM_PLANNING_EFFECT_BINDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/repository.hpp"

#include <algorithm>
#include <boost/compat/function_ref.hpp>
#include <cstddef>
#include <span>
#include <urd/elements/index.hpp>
#include <variant>

namespace tyr::formalism
{
/// What binds the conditions and effects of an action: a ground action's are bound already (Binder<GroundTag>, an empty
/// binding); a lifted action's are bound in a grounder's binding, their atoms' facts drawn from an FDR context
/// (Binder<LiftedTag>). Everything done over an action's conditions and effects is written once over a binder; only
/// binding and reading in a binding differ (bind, extends, for_each_fact, and planning's context_of).
template<TaskKind Kind>
struct Binder;

template<>
struct Binder<GroundTag>
{
};

template<>
struct Binder<LiftedTag>
{
    GroundingContext<Builder, Repository>* grounder;
    FDRContext* fdr;
};

/// Puts `objects` (an action binding, or one extended by an effect's or a choice's variables) into the binder's binding.
inline void bind(Binder<GroundTag> /*binder*/, std::span<const urd::index<Object>> /*objects*/) {}

inline void bind(Binder<LiftedTag> binder, std::span<const urd::index<Object>> objects)
{
    auto& binding = binder.grounder->binding();
    binding.clear();
    for (const auto object : objects)
        binding.push_back(object);
}

/// The objects of the binder's binding: none for a ground binder (its actions are bound already).
inline std::span<const urd::index<Object>> objects(Binder<GroundTag> /*binder*/) { return {}; }

inline std::span<const urd::index<Object>> objects(Binder<LiftedTag> binder)
{
    const auto& binding = binder.grounder->binding();
    return { binding.data(), binding.size() };
}

/// Appends `object` (one a durative action's start recorded for a timed effect) to the binder's binding: a ground
/// start records none.
inline void extend(Binder<GroundTag> /*binder*/, urd::index<Object> /*object*/) {}

inline void extend(Binder<LiftedTag> binder, urd::index<Object> object) { binder.grounder->binding().push_back(object); }

/// Whether the binder's binding extends `prefix` (a picked outcome's choice binding).
inline bool extends(Binder<GroundTag> /*binder*/, std::span<const urd::index<Object>> /*prefix*/) { return true; }

inline bool extends(Binder<LiftedTag> binder, std::span<const urd::index<Object>> prefix)
{
    const auto& binding = binder.grounder->binding();
    return binding.size() >= prefix.size() && std::ranges::equal(std::span(binding.data(), prefix.size()), prefix);
}

/// The number of objects an action's binding holds: its arity for a lifted action, none for a ground one (bound
/// already).
inline std::size_t binding_arity(ActionVariantView<GroundTag> /*action*/) { return 0; }

inline std::size_t binding_arity(ActionVariantView<LiftedTag> action) { return static_cast<std::size_t>(action.arity()); }

/// The number of objects a choice's variables bind beyond the binding it extends: none for a ground choice.
template<EnvironmentTag E>
std::size_t binding_arity(OneOfEffectView<GroundTag, E> /*choice*/)
{ return 0; }

template<EnvironmentTag E>
std::size_t binding_arity(OneOfEffectView<LiftedTag, E> choice)
{ return static_cast<std::size_t>(choice.arity()); }

template<EnvironmentTag E>
std::size_t binding_arity(ProbabilisticEffectView<GroundTag, E> /*choice*/)
{ return 0; }

template<EnvironmentTag E>
std::size_t binding_arity(ProbabilisticEffectView<LiftedTag, E> choice)
{ return static_cast<std::size_t>(choice.arity()); }

/// Called with a fact and whether it is positive (an add, or a positive condition).
using ForEachFact = boost::compat::function_ref<void(urd::data<FDRFact<FluentTag>>, bool)>;

/// Calls `callback(fact, positive)` with each fact of `facts`.
void for_each_fact(FDRFactListView<FluentTag> facts, bool positive, ForEachFact callback);

/// Calls `callback(fact, positive)` with the fact of each literal of `literals`, in the binder's binding.
void for_each_fact(LiteralListView<LiftedTag, FluentTag> literals, Binder<LiftedTag> binder, ForEachFact callback);

/// Calls `callback(fact, positive)` with the fact of each fluent literal of a condition, in the binder's binding.
void for_each_fact(ConjunctiveConditionView<GroundTag> condition, Binder<GroundTag> binder, ForEachFact callback);

void for_each_fact(ConjunctiveConditionView<LiftedTag> condition, Binder<LiftedTag> binder, ForEachFact callback);

/// Calls `callback(fact, adds)` with each fact a conditional effect writes, in the binder's binding: its deletes before
/// its adds (an atom both deleted and added ends up true).
void for_each_fact(ConditionalEffectView<GroundTag> effect, Binder<GroundTag> binder, ForEachFact callback);

void for_each_fact(ConditionalEffectView<LiftedTag> effect, Binder<LiftedTag> binder, ForEachFact callback);

/// An expression grounded in the binder's binding: a ground one as it is.
inline FunctionExpressionView<GroundTag> ground(FunctionExpressionView<GroundTag> expression, Binder<GroundTag> /*binder*/) { return expression; }

FunctionExpressionView<GroundTag> ground(FunctionExpressionView<LiftedTag> expression, Binder<LiftedTag> binder);

/// Effects of one action binding (`binding` empty for a ground action), as the action holds them: an action's own (or
/// its start's) or a durative action's end's conditional effects, or its timed effects (each its effect).
template<TaskKind Kind>
struct BoundEffects
{
    ActionVariantView<Kind> action;
    std::variant<ConditionalEffectListView<Kind>, TimedEffectListView<Kind>> effects;
    std::span<const urd::index<Object>> binding;
};

/// An outcome of a choice of `action` that nature picked, for one binding of the choice's variables: `binding` is the
/// action binding followed by the objects of the variables of the choice and of the choices it is nested in (empty for a
/// ground action). Its effects apply for the effect bindings that extend `binding`.
template<TaskKind Kind>
struct BoundPick
{
    ActionVariantView<Kind> action;
    ConditionalEffectListView<Kind> effects;
    std::span<const urd::index<Object>> binding;
};

/// Calls the callback once for each binding of an action's conditional effect in which it fires, put into the binder's
/// binding (which holds the action binding before and after): once for a ground effect whose condition holds.
template<TaskKind Kind>
using ForEachFiringBinding = boost::compat::function_ref<void(ActionVariantView<Kind>, ConditionalEffectView<Kind>, boost::compat::function_ref<void()>)>;
}  // namespace tyr::formalism

#endif
