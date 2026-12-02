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
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/fired_effects.hpp"
#include "tyr/planning/states/timeline_parts.hpp"
#include "tyr/planning/successors/effect_binder.hpp"

#include <boost/compat/function_ref.hpp>
#include <cstdint>
#include <span>
#include <urd/elements/builder.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
/// Collects into `fired` (emptied first) the effects of `effects` (each in its action binding) and of the picked outcomes
/// that fire, each for the bindings `for_each_firing_binding` gives it, `binder` binding them. False where the numeric
/// effects that fire conflict (`families`: their effect families, emptied first) or one is undefined.
template<TaskKind StateKind, typename Binder>
bool collect(std::span<const BoundEffects<typename BinderTraits<Binder>::Kind>> effects,
             std::span<const BoundPick<typename BinderTraits<Binder>::Kind>> picks,
             const StateContext<StateKind>& state,
             Binder binder,
             ForEachFiringBinding<typename BinderTraits<Binder>::Kind> for_each_firing_binding,
             FiredEffects& fired,
             formalism::EffectFamilyList& families);

/// collect of a ground action's effects, each where its condition holds in `state`.
template<TaskKind StateKind>
bool collect(formalism::ActionVariantView<GroundTag> action, const StateContext<StateKind>& state, FiredEffects& fired, formalism::EffectFamilyList& families);

/// Calls the callback once for each completed binding of a lifted action's conditional effect in which it fires, in the
/// binder's binding (which holds the action binding before and after).
using ForEachEffectBinding = boost::compat::function_ref<void(formalism::ConditionalEffectView<LiftedTag>, boost::compat::function_ref<void()>)>;

/// collect of a lifted action binding's effects (`binder`'s binding holds it), for the bindings `for_each_effect_binding`
/// gives each.
bool collect(formalism::ActionVariantView<LiftedTag> action,
             const StateContext<LiftedTag>& state,
             LiftedBinder binder,
             ForEachEffectBinding for_each_effect_binding,
             FiredEffects& fired,
             formalism::EffectFamilyList& families);

/// Writes into `successor` (caller-owned, not interned) the state of `parent` with `fired` applied: its deletes (where
/// the fact still holds), then its adds, its numeric effects in order on the successor's values so far (through the
/// parent context's pool and delta where values may depend on durations), its total-cost effects into the accumulators
/// (one per transition in a task without a metric); and into `delta` its exact changes relative to `parent`. Returns its
/// accumulators.
template<TaskKind Kind>
Accumulators apply_fired_effects(const StateContext<Kind>& parent,
                                 const FiredEffects& fired,
                                 urd::builder<State<Kind>, StateRepository<Kind>>& successor,
                                 StateDelta& delta);
}  // namespace tyr::planning

#endif
