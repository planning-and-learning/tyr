// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_FIRING_HPP_
#define TYR_PLANNING_SUCCESSORS_FIRING_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/effect_binder.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/programs/mapping.hpp"
#include "tyr/planning/states/timeline_parts.hpp"
#include "tyr/planning/successors/fired_effects.hpp"

#include <boost/compat/function_ref.hpp>
#include <cstdint>
#include <span>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
/// The effects a walk of kind Kind steps through: a ground action's formalism effects (each fires where its condition
/// holds), or the nodes of a lifted action program's mapping, which hold their effects and the rules of the bindings in
/// which they fire.
template<TaskKind Kind>
struct EffectNodes;

template<>
struct EffectNodes<GroundTag>
{
    using Effect = formalism::ConditionalEffectView<GroundTag>;
    using Effects = formalism::ConditionalEffectListView<GroundTag>;
    using TimedEffects = formalism::TimedEffectListView<GroundTag>;
};

/// The effects of a node of a lifted action program's mapping (an instantaneous action, or an outcome): those that fire
/// with its binding, and those that fire in the bindings of their rules.
struct MappedEffects
{
    std::span<const formalism::ConditionalEffectView<LiftedTag>> unconditional;
    std::span<const MappingConditionalEffect> conditional;
};

template<>
struct EffectNodes<LiftedTag>
{
    using Effect = const MappingConditionalEffect&;
    using Effects = MappedEffects;
    using TimedEffects = std::span<const MappingTimedEffect>;
};

/// The conditional effect of an effect node.
template<TaskKind Kind>
formalism::ConditionalEffectView<Kind> effect_of(formalism::ConditionalEffectView<Kind> effect)
{ return effect; }

inline formalism::ConditionalEffectView<LiftedTag> effect_of(const MappingConditionalEffect& effect) { return effect.effect; }

/// Effects of one action binding (`binding` empty for a ground action), as the action holds them: an action's own (or
/// its start's) or a durative action's end's conditional effects, or its timed effects (each its effect).
template<TaskKind Kind>
struct BoundEffects
{
    formalism::ActionVariantView<Kind> action;
    std::variant<typename EffectNodes<Kind>::Effects, typename EffectNodes<Kind>::TimedEffects> effects;
    std::span<const urd::index<formalism::Object>> binding;
};

/// An outcome of a choice of `action` that nature picked, for one binding of the choice's variables: `binding` is the
/// action binding followed by the objects of the variables of the choice and of the choices it is nested in (empty for a
/// ground action). Its effects apply for the effect bindings that extend `binding`.
template<TaskKind Kind>
struct BoundPick
{
    formalism::ActionVariantView<Kind> action;
    typename EffectNodes<Kind>::Effects effects;
    std::span<const urd::index<formalism::Object>> binding;
};

/// Calls the callback once for each binding of an action's effect in which it fires, put into the binder's binding
/// (which holds the action binding before and after): once for a ground effect whose condition holds.
template<TaskKind Kind>
using ForEachFiringBinding =
    boost::compat::function_ref<void(formalism::ActionVariantView<Kind>, typename EffectNodes<Kind>::Effect, boost::compat::function_ref<void()>)>;

/// Collects into `fired` (emptied first) the effects of `effects` (each in its action binding) and of the picked outcomes
/// that fire, each for the bindings `for_each_firing_binding` gives it, `binder` binding them. False where the numeric
/// effects that fire conflict (`families`: their effect families, emptied first) or one is undefined.
template<TaskKind StateKind, TaskKind Kind>
bool collect(std::span<const BoundEffects<Kind>> effects,
             std::span<const BoundPick<Kind>> picks,
             const ExtendedStateContext<StateKind>& state,
             formalism::Binder<Kind> binder,
             ForEachFiringBinding<Kind> for_each_firing_binding,
             FiredEffects& fired,
             formalism::EffectFamilyList& families);

/// collect of a ground action's effects, each where its condition holds in `state`.
template<TaskKind StateKind>
bool collect(formalism::ActionVariantView<GroundTag> action,
             const ExtendedStateContext<StateKind>& state,
             FiredEffects& fired,
             formalism::EffectFamilyList& families);

/// Calls the callback once for each completed binding of a lifted action's conditional effect in which it fires, in the
/// binder's binding (which holds the action binding before and after).
using ForEachEffectBinding = boost::compat::function_ref<void(const MappingConditionalEffect&, boost::compat::function_ref<void()>)>;

/// collect of a lifted action binding's effects `effects` (`binder`'s binding holds it): its unconditional ones, then the
/// others for the bindings `for_each_effect_binding` gives each.
bool collect(MappedEffects effects,
             const ExtendedStateContext<LiftedTag>& state,
             formalism::Binder<LiftedTag> binder,
             ForEachEffectBinding for_each_effect_binding,
             FiredEffects& fired,
             formalism::EffectFamilyList& families);

/// Writes into `successor` (caller-owned, not interned) the state of `parent` with `fired` applied: its deletes (where
/// the fact still holds), then its adds, its numeric effects in order on the successor's values so far (through the
/// parent context's pool and delta where values may depend on durations), its total-cost effects into the accumulators
/// (one per transition in a task without a metric); and into its delta its exact changes relative to `parent`. Returns its
/// accumulators.
template<TaskKind Kind>
Accumulators apply_fired_effects(const StateContext<Kind>& parent, const FiredEffects& fired, UnextendedStateBuilder<Kind>& successor);
}  // namespace tyr::planning

#endif
