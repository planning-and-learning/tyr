// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_EFFECT_BINDER_HPP_
#define TYR_PLANNING_SUCCESSORS_EFFECT_BINDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/applicability_lifted_decl.hpp"

#include <algorithm>
#include <cstddef>
#include <boost/compat/function_ref.hpp>
#include <span>
#include <variant>
#include <urd/elements/index.hpp>

namespace tyr::planning
{
/// What binds the effects a transition applies: a ground action's are bound already (GroundBinder, an empty binding);
/// a lifted action's are bound in a grounder's binding, their atoms' facts drawn from an FDR context (LiftedBinder).
/// Everything a transition does over its effects is written once over a binder; only binding and evaluating in a binding
/// differ (context_of, bind, extends, and the evaluation overloads of each context).
struct GroundBinder
{
};

struct LiftedBinder
{
    formalism::GroundingContext<formalism::Builder, formalism::Repository>* grounder;
    formalism::FDRContext* fdr;
};

/// The kind of the effects a binder binds.
template<typename Binder>
struct BinderTraits;

template<>
struct BinderTraits<GroundBinder>
{
    using Kind = GroundTag;
};

template<>
struct BinderTraits<LiftedBinder>
{
    using Kind = LiftedTag;
};

/// What conditions and effects evaluate in, in the state of `state` with `binder`'s binding: the state context itself
/// (ground), or an ApplicabilityContext over the grounder (lifted). `state` must outlive it.
template<TaskKind StateKind>
const StateContext<StateKind>& context_of(const StateContext<StateKind>& state, GroundBinder /*binder*/)
{ return state; }

inline ApplicabilityContext context_of(const StateContext<LiftedTag>& state, LiftedBinder binder) { return ApplicabilityContext { state, *binder.grounder, *binder.fdr }; }

/// Puts `objects` (an action binding, or one extended by an effect's or a choice's variables) into the binder's binding.
inline void bind(GroundBinder /*binder*/, std::span<const urd::index<formalism::Object>> /*objects*/) {}

inline void bind(LiftedBinder binder, std::span<const urd::index<formalism::Object>> objects)
{
    auto& binding = binder.grounder->binding();
    binding.clear();
    for (const auto object : objects)
        binding.push_back(object);
}

/// Whether the binder's binding extends `prefix` (a picked outcome's choice binding).
inline bool extends(GroundBinder /*binder*/, std::span<const urd::index<formalism::Object>> /*prefix*/) { return true; }

inline bool extends(LiftedBinder binder, std::span<const urd::index<formalism::Object>> prefix)
{
    const auto& binding = binder.grounder->binding();
    return binding.size() >= prefix.size() && std::ranges::equal(std::span(binding.data(), prefix.size()), prefix);
}

/// The number of objects an action's binding holds: its arity for a lifted action, none for a ground one (bound
/// already).
inline std::size_t binding_arity(formalism::ActionVariantView<GroundTag> /*action*/) { return 0; }

inline std::size_t binding_arity(formalism::ActionVariantView<LiftedTag> action) { return static_cast<std::size_t>(action.arity()); }

/// Effects of one action binding (`binding` empty for a ground action), as the action holds them: an action's own (or
/// its start's) or a durative action's end's conditional effects, or its timed effects (each its effect).
template<TaskKind Kind>
struct BoundEffects
{
    formalism::ActionVariantView<Kind> action;
    std::variant<formalism::ConditionalEffectListView<Kind>, formalism::TimedEffectListView<Kind>> effects;
    std::span<const urd::index<formalism::Object>> binding;
};

/// An outcome of a choice of `action` that nature picked, for one binding of the choice's variables: `binding` is the
/// action binding followed by the objects of the variables of the choice and of the choices it is nested in (empty for a
/// ground action). Its effects apply for the effect bindings that extend `binding`.
template<TaskKind Kind>
struct BoundPick
{
    formalism::ActionVariantView<Kind> action;
    formalism::ConditionalEffectListView<Kind> effects;
    std::span<const urd::index<formalism::Object>> binding;
};

/// Calls the callback once for each binding of an action's conditional effect in which it fires, put into the binder's
/// binding (which holds the action binding before and after): once for a ground effect whose condition holds.
template<TaskKind Kind>
using ForEachFiringBinding =
    boost::compat::function_ref<void(formalism::ActionVariantView<Kind>, formalism::ConditionalEffectView<Kind>, boost::compat::function_ref<void()>)>;
}  // namespace tyr::planning

#endif
