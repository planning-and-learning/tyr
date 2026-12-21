// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_TASKS_LIFTED_GROUNDER_HPP_
#define TYR_SRC_PLANNING_TASKS_LIFTED_GROUNDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/programs/mapping.hpp"
#include "tyr/planning/states/static_state.hpp"

#include <boost/compat/function_ref.hpp>
#include <optional>
#include <urd/repr/values/std_set.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// The grounding of a lifted task's records against its relaxed reachable model: the parts that no reachable atom can
/// satisfy are dropped (pruned).
using FluentAtoms = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>;
using DerivedAtoms = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>;

/// The FDR condition of a ground condition (the goal); none where no reachable atom satisfies it.
std::optional<formalism::ConjunctiveConditionView<GroundTag>>
create_ground_fdr_conjunctive_condition(formalism::ConjunctiveConditionView<GroundTag> element,
                                        const FluentAtoms& fluent_atoms,
                                        const DerivedAtoms& derived_atoms,
                                        const StaticState& static_state,
                                        const formalism::FDRContext& fdr_context,
                                        formalism::GroundingContext<formalism::Builder, formalism::Repository>& context);

/// The ground condition, conditional effect and axiom of a lifted one in the context's binding; none where it is pruned.
std::optional<formalism::ConjunctiveConditionView<GroundTag>> ground_pruned(formalism::ConjunctiveConditionView<LiftedTag> element,
                                                                            const FluentAtoms& fluent_atoms,
                                                                            const DerivedAtoms& derived_atoms,
                                                                            const StaticState& static_state,
                                                                            formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                                                                            const formalism::FDRContext& fdr_context);

std::optional<formalism::ConditionalEffectView<GroundTag>> ground_pruned(formalism::ConditionalEffectView<LiftedTag> element,
                                                                         const FluentAtoms& fluent_atoms,
                                                                         const DerivedAtoms& derived_atoms,
                                                                         const StaticState& static_state,
                                                                         formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                                                                         const formalism::FDRContext& fdr_context);

std::optional<formalism::AxiomView<GroundTag>> ground_pruned(formalism::AxiomView<LiftedTag> element,
                                                             const FluentAtoms& fluent_atoms,
                                                             const DerivedAtoms& derived_atoms,
                                                             const StaticState& static_state,
                                                             formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                                                             const formalism::FDRContext& fdr_context);

/// Grounds a lifted condition in the context's binding: its ground condition, none where it is pruned.
using ConditionGrounder =
    boost::compat::function_ref<std::optional<formalism::ConjunctiveConditionView<GroundTag>>(formalism::ConjunctiveConditionView<LiftedTag>)>;

/// Grounds a lifted conditional effect in the context's binding: its ground effect, none where it is pruned.
using EffectGrounder = boost::compat::function_ref<std::optional<formalism::ConditionalEffectView<GroundTag>>(formalism::ConditionalEffectView<LiftedTag>)>;

/// `fire(effect, callback)` puts each binding in which a mapped conditional effect fires, extending the action binding in
/// the context's binding, into the context's binding and calls `callback`.
using EffectFiring = boost::compat::function_ref<void(const MappingConditionalEffect&, boost::compat::function_ref<void()>)>;

/// Grounds the action binding in the context's binding of `element`, the action or durative action its variant is,
/// walking its mapping `mapped`: its effects for each binding in which they fire, its choices for each binding of their
/// variables in which an effect of their outcomes fires. Parts that `ground_condition` or `ground_effect` prune are
/// dropped; none where the action's condition is pruned, a durative action's start, end or over-all condition is, or an
/// instantaneous action changes nothing.
std::optional<formalism::ActionVariantView<GroundTag>> ground_action(formalism::ActionVariantView<LiftedTag> element,
                                                                     const MappingActionVariant& mapped,
                                                                     formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                                                                     ConditionGrounder ground_condition,
                                                                     EffectGrounder ground_effect,
                                                                     EffectFiring fire);

}

#endif
