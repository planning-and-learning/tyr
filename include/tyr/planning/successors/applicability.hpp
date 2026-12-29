// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_APPLICABILITY_HPP_
#define TYR_PLANNING_SUCCESSORS_APPLICABILITY_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/expression_fold.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/static_state.hpp"
#include "tyr/planning/states/timeline_view.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstdint>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{

/**
 * evaluate
 */

template<EvaluationContext C>
bool evaluate(formalism::BinaryOperatorView<element_kind_t<C>, formalism::BooleanOperatorKind> element, const C& context);

template<StateEvaluationContext C>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const C& context);

template<StateEvaluationContext C>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const C& context);

template<EvaluationContext C>
ygg::float_t evaluate(formalism::Duration element, const C& context);

/// The number of an expression in a state (?duration the context's: StateContext::duration).
template<EvaluationContext C>
ygg::float_t evaluate(formalism::FunctionExpressionView<element_kind_t<C>> element, const C& context);

template<EvaluationContext C, formalism::FactKind T>
ygg::float_t evaluate(formalism::NumericEffectView<element_kind_t<C>, T> element, const C& context);

/**
 * is_applicable_if_fires
 */

template<TaskKind Kind>
bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                            const ExtendedStateContext<Kind>& context,
                            formalism::EffectFamilyList& ref_fluent_effect_families);

template<TaskKind Kind>
bool is_applicable_if_fires(formalism::ConditionalEffectListView<GroundTag> elements,
                            const ExtendedStateContext<Kind>& context,
                            formalism::EffectFamilyList& out_fluent_effect_families);

/**
 * is_applicable
 */

template<TaskKind Kind>
bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const ExtendedStateContext<Kind>& context);

template<EvaluationContext C, formalism::FactKind T>
bool is_applicable(formalism::LiteralListView<element_kind_t<C>, T> elements, const C& context);

template<formalism::PolarityKind P, TaskKind Kind>
bool is_applicable(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<Kind>& context);

template<formalism::PolarityKind P, TaskKind Kind>
bool is_applicable(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<Kind>& context);

template<EvaluationContext C>
bool is_applicable(formalism::BooleanOperatorView<element_kind_t<C>> element, const C& context);

template<EvaluationContext C>
bool is_applicable(formalism::BooleanOperatorListView<element_kind_t<C>> elements, const C& context);

template<EvaluationContext C>
bool is_applicable(formalism::NumericEffectView<element_kind_t<C>, formalism::FluentTag> element,
                   const C& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families);

template<EvaluationContext C>
bool is_applicable(formalism::NumericEffectOperatorListView<element_kind_t<C>, formalism::FluentTag> elements,
                   const C& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families);

template<EvaluationContext C>
bool is_applicable(formalism::NumericEffectView<element_kind_t<C>, formalism::TotalCostTag> element, const C& context);

// GroundConjunctiveCondition

template<TaskKind Kind>
bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const ExtendedStateContext<Kind>& context);

// ConjunctiveEffect

template<EvaluationContext C>
bool is_applicable(formalism::ConjunctiveEffectView<element_kind_t<C>> element, const C& context, formalism::EffectFamilyList& ref_fluent_effect_families);

// GroundAction

template<TaskKind Kind>
bool is_applicable(formalism::ActionVariantView<GroundTag> element,
                   const ExtendedStateContext<Kind>& context,
                   formalism::EffectFamilyList& out_fluent_effect_families);

// Axiom

template<EvaluationContext C>
bool is_applicable(formalism::AxiomView<element_kind_t<C>> element, const C& context);

/**
 * is_statically_applicable
 */

bool is_statically_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StaticState& static_state);

bool is_statically_applicable(formalism::LiteralListView<GroundTag, formalism::StaticTag> elements, const StaticState& static_state);

// GroundConjunctiveCondition

bool is_statically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StaticState& static_state);

// GroundAction

bool is_statically_applicable(formalism::ActionVariantView<GroundTag> element, const StaticState& static_state);

// GroundAxiom

bool is_statically_applicable(formalism::AxiomView<GroundTag> element, const StaticState& static_state);

/**
 * is_dynamically_applicable
 */

// GroundConjunctiveCondition

template<TaskKind Kind>
bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const ExtendedStateContext<Kind>& context);

/// Whether `element` holds in `state`, reached with `accumulators`: extended by `axioms` only where `element` reads derived
/// atoms.
template<TaskKind Kind>
bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element,
                               const std::type_identity_t<UnextendedStateBuilderView<Kind>>& state,
                               const Accumulators& accumulators,
                               AxiomEvaluator<Kind>& axioms);

/// Whether `context`'s state reaches `goal`: no action is open, no due timed literal is unprocessed, and `goal` holds
/// now and after every later group of timed literals (the final state holds all literals: the PDDL book, section 5.3).
template<TaskKind Kind>
bool reaches_goal(formalism::ConjunctiveConditionView<GroundTag> goal, const ExtendedStateContext<Kind>& context, AxiomEvaluator<Kind>& axioms);

/// As above, for a goal without derived atoms.
template<TaskKind Kind>
bool reaches_goal(formalism::ConjunctiveConditionView<GroundTag> goal, const StateContext<Kind>& context, AxiomEvaluator<Kind>& axioms);

/**
 * is_consistent
 */

// GroundConjunctiveCondition

bool is_consistent(formalism::ConjunctiveConditionView<GroundTag> element,
                   urd::Map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>& fluent_assign,
                   urd::Map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>& derived_assign);

// GroundAction

bool is_consistent(formalism::ActionVariantView<GroundTag> element,
                   urd::Map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>& out_fluent_assign,
                   urd::Map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>& out_derived_assign);

// GroundAxiom

bool is_consistent(formalism::AxiomView<GroundTag> element,
                   urd::Map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>& out_fluent_assign,
                   urd::Map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>& out_derived_assign);

/**
 * evaluate
 */

template<EvaluationContext C>
bool evaluate(formalism::BinaryOperatorView<element_kind_t<C>, formalism::BooleanOperatorKind> element, const C& context)
{
    // Sequenced: lifted evaluation grounds subterms (mutating the context), and argument evaluation order is
    // unspecified (gcc and clang disagree). rhs-first preserves the historical gcc order.
    const auto rhs = evaluate(element.right_operand(), context);
    const auto lhs = evaluate(element.left_operand(), context);
    return formalism::apply(element.operation(), lhs, rhs);
}

template<StateEvaluationContext C>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const C& context)
{ return context.task().static_state().get(element); }

template<StateEvaluationContext C>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const C& context)
{ return context.numeric_storage().get(element.index()); }

/// total-cost and total-time: the plan's (the context's accumulators).
template<StateEvaluationContext C>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalCostTag> /*element*/, const C& context)
{ return context.accumulators().total_cost; }

template<StateEvaluationContext C>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalTimeTag> /*element*/, const C& context)
{ return context.accumulators().total_time; }

/// ?duration: the duration the start of the durative action being applied fixed (std::logic_error elsewhere: the
/// translator accepts ?duration only there).
template<EvaluationContext C>
ygg::float_t evaluate(formalism::Duration, const C& context)
{
    const auto duration = state_context_of(context).duration();
    if (!duration.has_value())
        throw std::logic_error("?duration read where no durative action fixed it.");
    return *duration;
}

/// An expression's number in a state: its leaves read from the state (evaluate: a lifted context grounds them), its
/// operations applied (formalism::fold: the right operand first, so that grounding is deterministic).
template<EvaluationContext C>
struct NumericEvaluation : formalism::OperatorAlgebra
{
    using Value = ygg::float_t;

    const C* context;

    [[nodiscard]] Value number(ygg::float_t value) const { return value; }

    template<typename Leaf>
    [[nodiscard]] Value leaf(const Leaf& part) const
    { return evaluate(part, *context); }
};

template<EvaluationContext C>
ygg::float_t evaluate(formalism::FunctionExpressionView<element_kind_t<C>> element, const C& context)
{
    auto algebra = NumericEvaluation<C> { {}, &context };
    return formalism::fold<element_kind_t<C>>(element, algebra);
}

template<EvaluationContext C, formalism::FactKind T>
ygg::float_t evaluate(formalism::NumericEffectView<element_kind_t<C>, T> element, const C& context)
{
    // Sequenced for the same reason as the boolean operator above. An auxiliary effect increases total-cost (PDDL:
    // total-time is the plan's duration, no effect's).
    const auto fexpr_value = evaluate(element.fexpr(), context);
    if constexpr (std::same_as<T, formalism::TotalCostTag>)
        return formalism::apply(element.operation(), state_context_of(context).accumulators().total_cost, fexpr_value);
    else
    {
        const auto fterm_value = evaluate(element.fterm(), context);
        return formalism::apply(element.operation(), fterm_value, fexpr_value);
    }
}

/**
 * is_applicable_if_fires
 */

template<TaskKind Kind>
bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                            const ExtendedStateContext<Kind>& context,
                            formalism::EffectFamilyList& ref_fluent_effect_families)
{
    const auto effect = element.effect();
    if (effect.numeric_effects().empty() && !effect.total_cost_effect().has_value())
        return true;

    if (!is_applicable(element.condition(), context))
        return true;

    // Important: only modify effect families if condition is satisfied
    return is_applicable(effect, context, ref_fluent_effect_families);
}

template<TaskKind Kind>
bool is_applicable_if_fires(formalism::ConditionalEffectListView<GroundTag> elements,
                            const ExtendedStateContext<Kind>& context,
                            formalism::EffectFamilyList& out_fluent_effect_families)
{
    out_fluent_effect_families.clear();

    return std::all_of(elements.begin(),
                       elements.end(),
                       [&](auto&& cond_effect) { return is_applicable_if_fires(cond_effect, context, out_fluent_effect_families); });
}

/**
 * is_applicable
 */

template<TaskKind Kind>
bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StateContext<Kind>& context)
{ return context.task().static_state().test(element.atom()) == element.polarity(); }

template<TaskKind Kind>
bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const ExtendedStateContext<Kind>& context)
{ return context.atom_storage().test(element.atom().index()) == element.polarity(); }

template<EvaluationContext C, formalism::FactKind T>
bool is_applicable(formalism::LiteralListView<element_kind_t<C>, T> elements, const C& context)
{
    return std::all_of(elements.begin(), elements.end(), [&](auto&& arg) { return is_applicable(arg, context); });
}

template<formalism::PolarityKind P, TaskKind Kind>
bool is_applicable(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<Kind>& context)
{
    assert(element.has_value());

    const auto value = context.fact_storage().get(element.variable().index());

    if constexpr (std::same_as<P, formalism::PositiveTag>)
        return value == element.value();
    else if constexpr (std::same_as<P, formalism::NegativeTag>)
        return value != element.value();
    else
        static_assert(false, "Missing case");
}

template<formalism::PolarityKind P, TaskKind Kind>
bool is_applicable(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<Kind>& context)
{
    return std::all_of(elements.begin(), elements.end(), [&](auto&& arg) { return is_applicable<P>(arg, context); });
}

template<EvaluationContext C>
bool is_applicable(formalism::BooleanOperatorView<element_kind_t<C>> element, const C& context)
{ return evaluate(element, context); }

template<EvaluationContext C>
bool is_applicable(formalism::BooleanOperatorListView<element_kind_t<C>> elements, const C& context)
{
    return std::all_of(elements.begin(), elements.end(), [&](auto&& arg) { return is_applicable(arg, context); });
}

/// The function term a numeric effect writes: a ground effect's own.
template<TaskKind Kind>
std::optional<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>>
written_term(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element, const StateContext<Kind>& /*context*/)
{ return element.fterm().index(); }

template<EvaluationContext C>
bool is_applicable(formalism::NumericEffectView<element_kind_t<C>, formalism::FluentTag> element,
                   const C& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families)
{
    const auto written = written_term(element, context);
    if (!written.has_value())
        return false;  /// the written term is undefined and the operator is not assign

    const auto fterm_index = *written;
    if (ref_fluent_effect_families.size() <= fterm_index.value)
        ref_fluent_effect_families.resize(fterm_index.value + 1, formalism::EffectFamily::None);

    // Check non-conflicting effects
    const auto family = formalism::effect_family(element.operation());
    if (!formalism::is_compatible_effect_family(family, ref_fluent_effect_families[fterm_index.value]))
        return false;  /// incompatible effects

    ref_fluent_effect_families[fterm_index.value] = family;

    // Check fterm is well-defined in context (a value that depends on a duration is)
    if (element.operation() != formalism::NumericEffectOperatorKind::Assign && !state_context_of(context).has_value(fterm_index))
        return false;  /// target function is undefined and operator is not assign

    // Check fexpr is well-defined in context
    return !std::isnan(evaluate(element.fexpr(), context));
}

template<EvaluationContext C>
bool is_applicable(formalism::NumericEffectOperatorListView<element_kind_t<C>, formalism::FluentTag> elements,
                   const C& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families)
{
    return std::all_of(elements.begin(), elements.end(), [&](auto&& arg) { return is_applicable(arg, context, ref_fluent_effect_families); });
}

template<EvaluationContext C>
bool is_applicable(formalism::NumericEffectView<element_kind_t<C>, formalism::TotalCostTag> element, const C& context)
{
    // Check fexpr is well-defined in context.
    return !std::isnan(evaluate(element.fexpr(), context));
}

// GroundConjunctiveCondition

template<TaskKind Kind>
bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const ExtendedStateContext<Kind>& context)
{
    return is_applicable(element.literals(formalism::StaticTag {}), context)                            //
           && is_applicable<formalism::PositiveTag>(element.facts(formalism::PositiveTag {}), context)  //
           && is_applicable<formalism::NegativeTag>(element.facts(formalism::NegativeTag {}), context)  //
           && is_applicable(element.literals(formalism::DerivedTag {}), context)                        //
           && is_applicable(element.numeric_constraints(), context);
}

// ConjunctiveEffect

template<EvaluationContext C>
bool is_applicable(formalism::ConjunctiveEffectView<element_kind_t<C>> element, const C& context, formalism::EffectFamilyList& ref_fluent_effect_families)
{
    return is_applicable(element.numeric_effects(), context, ref_fluent_effect_families)
           && (!element.total_cost_effect().has_value() || is_applicable(element.total_cost_effect().value(), context));
}

// GroundAction

template<TaskKind Kind>
bool is_applicable(formalism::ActionVariantView<GroundTag> element,
                   const ExtendedStateContext<Kind>& context,
                   formalism::EffectFamilyList& out_fluent_effect_families)
{
    return is_applicable(formalism::condition_of(element), context)
           && is_applicable_if_fires(formalism::effects_of(element), context, out_fluent_effect_families);
}

// Axiom

template<EvaluationContext C>
bool is_applicable(formalism::AxiomView<element_kind_t<C>> element, const C& context)
{ return is_applicable(element.body(), context); }

/**
 * is_statically_applicable
 */

inline bool is_statically_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StaticState& static_state)
{ return static_state.test(element.atom()) == element.polarity(); }

inline bool is_statically_applicable(formalism::LiteralListView<GroundTag, formalism::StaticTag> elements, const StaticState& static_state)
{
    return std::all_of(elements.begin(), elements.end(), [&](auto&& arg) { return is_statically_applicable(arg, static_state); });
}

// GroundConjunctiveCondition

inline bool is_statically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StaticState& static_state)
{ return is_statically_applicable(element.literals(formalism::StaticTag {}), static_state); }

// GroundAction

inline bool is_statically_applicable(formalism::ActionVariantView<GroundTag> element, const StaticState& static_state)
{ return is_statically_applicable(formalism::condition_of(element), static_state); }

// GroundAxiom

inline bool is_statically_applicable(formalism::AxiomView<GroundTag> element, const StaticState& static_state)
{ return is_statically_applicable(element.body(), static_state); }

/**
 * is_dynamically_applicable
 */

// GroundConjunctiveCondition

/// What `element` reads of an unextended state: its facts and numeric constraints, not its derived literals.
template<TaskKind Kind>
bool is_unextended_part_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<Kind>& context)
{
    return is_applicable<formalism::PositiveTag>(element.facts(formalism::PositiveTag {}), context)     //
           && is_applicable<formalism::NegativeTag>(element.facts(formalism::NegativeTag {}), context)  //
           && is_applicable(element.numeric_constraints(), context);
}

template<TaskKind Kind>
bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const ExtendedStateContext<Kind>& context)
{ return is_unextended_part_applicable<Kind>(element, context) && is_applicable(element.literals(formalism::DerivedTag {}), context); }

/**
 * is_consistent
 */

// GroundConjunctiveCondition

inline bool is_consistent(formalism::ConjunctiveConditionView<GroundTag> element,
                          urd::Map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>& fluent_assign,
                          urd::Map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>& derived_assign)
{
    for (const auto fact : element.facts(formalism::PositiveTag {}))
    {
        const auto var = fact.variable().index();
        const auto val = fact.value();

        if (const auto it = fluent_assign.find(var); it != fluent_assign.end())
        {
            if (it->second != val)
                return false;
        }
        else
        {
            fluent_assign.emplace(var, val);
        }
    }

    for (const auto fact : element.facts(formalism::NegativeTag {}))
    {
        const auto var = fact.variable().index();
        const auto val = fact.value();

        if (const auto it = fluent_assign.find(var); it != fluent_assign.end())
        {
            if (it->second == val)
                return false;
        }
    }

    for (const auto literal : element.literals(formalism::DerivedTag {}))
    {
        const auto atom = literal.atom().index();
        const auto pol = literal.polarity();

        if (const auto it = derived_assign.find(atom); it != derived_assign.end())
        {
            if (it->second != pol)
                return false;
        }
        else
        {
            derived_assign.emplace(atom, pol);
        }
    }

    return true;
}

// GroundAction

inline bool is_consistent(formalism::ActionVariantView<GroundTag> element,
                          urd::Map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>& out_fluent_assign,
                          urd::Map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>& out_derived_assign)
{
    out_fluent_assign.clear();
    out_derived_assign.clear();
    return is_consistent(formalism::condition_of(element), out_fluent_assign, out_derived_assign);
}

// GroundAxiom

inline bool is_consistent(formalism::AxiomView<GroundTag> element,
                          urd::Map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>& out_fluent_assign,
                          urd::Map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>& out_derived_assign)
{
    out_fluent_assign.clear();
    out_derived_assign.clear();
    return is_consistent(element.body(), out_fluent_assign, out_derived_assign);
}

}

#ifndef TYR_HEADER_INSTANTIATION

namespace tyr::planning
{
extern template bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const ExtendedStateContext<LiftedTag>& context);
extern template bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const ExtendedStateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<GroundTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const ExtendedStateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<GroundTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const ExtendedStateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::Duration element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::Duration element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<GroundTag>& context);

extern template bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const ExtendedStateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element, const ExtendedStateContext<GroundTag>& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const ExtendedStateContext<GroundTag>& context);

/**
 * is_applicable_if_fires
 */

extern template bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                                            const ExtendedStateContext<LiftedTag>& context,
                                            formalism::EffectFamilyList& ref_fluent_effect_families);
extern template bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                                            const ExtendedStateContext<GroundTag>& context,
                                            formalism::EffectFamilyList& ref_fluent_effect_families);

extern template bool is_applicable_if_fires(formalism::ConditionalEffectListView<GroundTag> elements,
                                            const ExtendedStateContext<LiftedTag>& context,
                                            formalism::EffectFamilyList& out_fluent_effect_families);
extern template bool is_applicable_if_fires(formalism::ConditionalEffectListView<GroundTag> elements,
                                            const ExtendedStateContext<GroundTag>& context,
                                            formalism::EffectFamilyList& out_fluent_effect_families);

/**
 * is_applicable
 */

extern template bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StateContext<GroundTag>& context);

extern template bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const ExtendedStateContext<GroundTag>& context);

extern template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::StaticTag> elements, const ExtendedStateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::DerivedTag> elements, const ExtendedStateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::StaticTag> elements, const ExtendedStateContext<GroundTag>& context);
extern template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::DerivedTag> elements, const ExtendedStateContext<GroundTag>& context);

extern template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<GroundTag>& context);
extern template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<GroundTag>& context);

extern template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<LiftedTag>& context);
extern template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<LiftedTag>& context);
extern template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<GroundTag>& context);
extern template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<GroundTag>& context);

extern template bool is_applicable(formalism::BooleanOperatorListView<GroundTag> elements, const ExtendedStateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::BooleanOperatorListView<GroundTag> elements, const ExtendedStateContext<GroundTag>& context);

extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element,
                                   const ExtendedStateContext<LiftedTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);
extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element,
                                   const ExtendedStateContext<GroundTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);

extern template bool is_applicable(formalism::NumericEffectOperatorListView<GroundTag, formalism::FluentTag> elements,
                                   const ExtendedStateContext<LiftedTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);
extern template bool is_applicable(formalism::NumericEffectOperatorListView<GroundTag, formalism::FluentTag> elements,
                                   const ExtendedStateContext<GroundTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);

extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const ExtendedStateContext<GroundTag>& context);

// GroundConjunctiveCondition

extern template bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const ExtendedStateContext<GroundTag>& context);

// GroundConjunctiveEffect

extern template bool is_applicable(formalism::ConjunctiveEffectView<GroundTag> element,
                                   const ExtendedStateContext<LiftedTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);
extern template bool is_applicable(formalism::ConjunctiveEffectView<GroundTag> element,
                                   const ExtendedStateContext<GroundTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);

// GroundAction

extern template bool is_applicable(formalism::ActionVariantView<GroundTag> element,
                                   const ExtendedStateContext<LiftedTag>& context,
                                   formalism::EffectFamilyList& out_fluent_effect_families);
extern template bool is_applicable(formalism::ActionVariantView<GroundTag> element,
                                   const ExtendedStateContext<GroundTag>& context,
                                   formalism::EffectFamilyList& out_fluent_effect_families);

// GroundAxiom

extern template bool is_applicable(formalism::AxiomView<GroundTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::AxiomView<GroundTag> element, const ExtendedStateContext<GroundTag>& context);

/**
 * is_dynamically_applicable
 */

// GroundConjunctiveCondition

extern template bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const ExtendedStateContext<LiftedTag>& context);
extern template bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const ExtendedStateContext<GroundTag>& context);
}

#endif

#endif
