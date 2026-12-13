// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/applicability.hpp"

#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <ranges>

namespace tyr::planning
{

template<TaskKind Kind>
bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element,
                               const StateContext<Kind>& context,
                               StateBuilder<Kind>& state,
                               AxiomEvaluator<Kind>& axioms)
{
    const auto& repository = context.fact_storage().context();
    if (!std::ranges::empty(element.literals<formalism::DerivedTag>()))
    {
        state.clear_extended_part();
        axioms.extend(state, repository);
    }
    return is_dynamically_applicable(element, StateContext<Kind>(repository, state, context.accumulators()));
}

template bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag>,
                                        const StateContext<GroundTag>&,
                                        StateBuilder<GroundTag>&,
                                        AxiomEvaluator<GroundTag>&);
template bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag>,
                                        const StateContext<LiftedTag>&,
                                        StateBuilder<LiftedTag>&,
                                        AxiomEvaluator<LiftedTag>&);

}

#ifndef TYR_HEADER_INSTANTIATION

namespace tyr::planning
{

template bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<LiftedTag>& context);
template bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<GroundTag>& context);

template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<LiftedTag>& context);
template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<GroundTag>& context);

template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<LiftedTag>& context);
template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<GroundTag>& context);

template ygg::float_t evaluate(formalism::Duration element, const StateContext<LiftedTag>& context);
template ygg::float_t evaluate(formalism::Duration element, const StateContext<GroundTag>& context);

template ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<LiftedTag>& context);
template ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<GroundTag>& context);

template bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const StateContext<LiftedTag>& context);
template bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const StateContext<GroundTag>& context);

template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element, const StateContext<LiftedTag>& context);
template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<LiftedTag>& context);
template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element, const StateContext<GroundTag>& context);
template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<GroundTag>& context);

/**
 * is_applicable_if_fires
 */

template bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                                     const StateContext<LiftedTag>& context,
                                     formalism::EffectFamilyList& ref_fluent_effect_families);
template bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                                     const StateContext<GroundTag>& context,
                                     formalism::EffectFamilyList& ref_fluent_effect_families);

template bool is_applicable_if_fires(formalism::ConditionalEffectListView<GroundTag> elements,
                                     const StateContext<LiftedTag>& context,
                                     formalism::EffectFamilyList& out_fluent_effect_families);
template bool is_applicable_if_fires(formalism::ConditionalEffectListView<GroundTag> elements,
                                     const StateContext<GroundTag>& context,
                                     formalism::EffectFamilyList& out_fluent_effect_families);

/**
 * is_applicable
 */

template bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StateContext<LiftedTag>& context);
template bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StateContext<GroundTag>& context);

template bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const StateContext<LiftedTag>& context);
template bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const StateContext<GroundTag>& context);

template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::StaticTag> elements, const StateContext<LiftedTag>& context);
template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::DerivedTag> elements, const StateContext<LiftedTag>& context);
template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::StaticTag> elements, const StateContext<GroundTag>& context);
template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::DerivedTag> elements, const StateContext<GroundTag>& context);

template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<LiftedTag>& context);
template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<LiftedTag>& context);
template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<GroundTag>& context);
template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<GroundTag>& context);

template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<LiftedTag>& context);
template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<LiftedTag>& context);
template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<GroundTag>& context);
template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<GroundTag>& context);

template bool is_applicable(formalism::BooleanOperatorListView<GroundTag> elements, const StateContext<LiftedTag>& context);
template bool is_applicable(formalism::BooleanOperatorListView<GroundTag> elements, const StateContext<GroundTag>& context);

template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element,
                            const StateContext<LiftedTag>& context,
                            formalism::EffectFamilyList& ref_fluent_effect_families);
template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element,
                            const StateContext<GroundTag>& context,
                            formalism::EffectFamilyList& ref_fluent_effect_families);

template bool is_applicable(formalism::NumericEffectOperatorListView<GroundTag, formalism::FluentTag> elements,
                            const StateContext<LiftedTag>& context,
                            formalism::EffectFamilyList& ref_fluent_effect_families);
template bool is_applicable(formalism::NumericEffectOperatorListView<GroundTag, formalism::FluentTag> elements,
                            const StateContext<GroundTag>& context,
                            formalism::EffectFamilyList& ref_fluent_effect_families);

template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<LiftedTag>& context);
template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<GroundTag>& context);

// GroundConjunctiveCondition

template bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<LiftedTag>& context);
template bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<GroundTag>& context);

// GroundConjunctiveEffect

template bool is_applicable(formalism::ConjunctiveEffectView<GroundTag> element,
                            const StateContext<LiftedTag>& context,
                            formalism::EffectFamilyList& ref_fluent_effect_families);
template bool is_applicable(formalism::ConjunctiveEffectView<GroundTag> element,
                            const StateContext<GroundTag>& context,
                            formalism::EffectFamilyList& ref_fluent_effect_families);

// GroundAction

template bool
is_applicable(formalism::ActionVariantView<GroundTag> element, const StateContext<LiftedTag>& context, formalism::EffectFamilyList& out_fluent_effect_families);
template bool
is_applicable(formalism::ActionVariantView<GroundTag> element, const StateContext<GroundTag>& context, formalism::EffectFamilyList& out_fluent_effect_families);

// GroundAxiom

template bool is_applicable(formalism::AxiomView<GroundTag> element, const StateContext<LiftedTag>& context);
template bool is_applicable(formalism::AxiomView<GroundTag> element, const StateContext<GroundTag>& context);

/**
 * is_dynamically_applicable
 */

// GroundConjunctiveCondition

template bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<LiftedTag>& context);
template bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<GroundTag>& context);

}

#endif
