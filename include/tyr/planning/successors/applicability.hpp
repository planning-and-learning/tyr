// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_APPLICABILITY_HPP_
#define TYR_PLANNING_SUCCESSORS_APPLICABILITY_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/expression_fold.hpp"
#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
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
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/static_state.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/monitor_program.hpp"
#include "tyr/planning/successors/symbolic_scope_builder.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstdint>
#include <iterator>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat.hpp>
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

template<TaskKind Kind>
bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalCostTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalTimeTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::Duration element, const StateContext<Kind>& context);

/// (is-violated name): the violations of the preference if the plan ends in the state (closed under the axioms).
template<TaskKind Kind>
ygg::float_t evaluate(formalism::PreferenceView element, const StateContext<Kind>& context);

/// The value of an expression in a state as Value: a number (ygg::float_t; ?duration none, NaN), or, through the
/// context's symbolic scope (which it must have), a node of its pool (a number node where it reads no duration): ?duration and the values that depend on durations not
/// fixed yet, a number where it reads none.
template<typename Value = ygg::float_t, TaskKind Kind>
Value evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<Kind>& context);

template<TaskKind Kind, formalism::FactKind T>
ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, T> element, const StateContext<Kind>& context);

/**
 * is_applicable_if_fires
 */

template<TaskKind Kind>
bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                            const StateContext<Kind>& context,
                            formalism::EffectFamilyList& ref_fluent_effect_families);

template<TaskKind Kind>
bool is_applicable_if_fires(formalism::ConditionalEffectListView<GroundTag> elements,
                            const StateContext<Kind>& context,
                            formalism::EffectFamilyList& out_fluent_effect_families);

/**
 * is_applicable
 */

template<TaskKind Kind>
bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const StateContext<Kind>& context);

template<TaskKind Kind, formalism::FactKind T>
bool is_applicable(formalism::LiteralListView<GroundTag, T> elements, const StateContext<Kind>& context);

template<formalism::PolarityKind P, TaskKind Kind>
bool is_applicable(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<Kind>& context);

template<formalism::PolarityKind P, TaskKind Kind>
bool is_applicable(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<Kind>& context);

template<TaskKind Kind>
bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
bool is_applicable(formalism::BooleanOperatorListView<GroundTag> elements, const StateContext<Kind>& context);

template<TaskKind Kind>
bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element,
                   const StateContext<Kind>& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families);

template<TaskKind Kind>
bool is_applicable(formalism::NumericEffectOperatorListView<GroundTag, formalism::FluentTag> elements,
                   const StateContext<Kind>& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families);

template<TaskKind Kind>
bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<Kind>& context);

// GroundConjunctiveCondition

template<TaskKind Kind>
bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<Kind>& context);

// GroundConjunctiveEffect

template<TaskKind Kind>
bool is_applicable(formalism::ConjunctiveEffectView<GroundTag> element,
                   const StateContext<Kind>& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families);

// GroundAction

template<TaskKind Kind>
bool is_applicable(formalism::ActionVariantView<GroundTag> element, const StateContext<Kind>& context, formalism::EffectFamilyList& out_fluent_effect_families);

// GroundAxiom

template<TaskKind Kind>
bool is_applicable(formalism::AxiomView<GroundTag> element, const StateContext<Kind>& context);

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
bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<Kind>& context);

/**
 * is_consistent
 */

// GroundConjunctiveCondition

bool is_consistent(formalism::ConjunctiveConditionView<GroundTag> element,
                   urd::Store<urd::map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>>& fluent_assign,
                   urd::Store<urd::map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>>& derived_assign);

// GroundAction

bool is_consistent(formalism::ActionVariantView<GroundTag> element,
                   urd::Store<urd::map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>>& out_fluent_assign,
                   urd::Store<urd::map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>>& out_derived_assign);

// GroundAxiom

bool is_consistent(formalism::AxiomView<GroundTag> element,
                   urd::Store<urd::map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>>& out_fluent_assign,
                   urd::Store<urd::map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>>& out_derived_assign);

/**
 * evaluate
 */

template<TaskKind Kind>
bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<Kind>& context)
{ return formalism::apply(element.operation(), evaluate(element.left_operand(), context), evaluate(element.right_operand(), context)); }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<Kind>& context)
{ return context.task().static_state().get(element); }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<Kind>& context)
{ return context.numeric_storage().get(element.index()); }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalCostTag> /*element*/, const StateContext<Kind>& context)
{ return context.accumulators().total_cost; }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalTimeTag> /*element*/, const StateContext<Kind>& context)
{ return context.accumulators().total_time; }

/// ?duration has no number without a symbolic scope (a transition of a durative action gives it one).
template<TaskKind Kind>
ygg::float_t evaluate(formalism::Duration, const StateContext<Kind>&)
{ return std::numeric_limits<ygg::float_t>::quiet_NaN(); }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::PreferenceView element, const StateContext<Kind>& context)
{
    const auto preferences = context.task().task().preferences();
    for (std::size_t position = 0; position < preferences.size(); ++position)
        if (std::string_view(preferences[position].name()) == std::string_view(element.name()))
            return preference_violations(context, context.task().monitors()).at(position);
    return 0;
}

/// An expression's number in a state: its leaves read from the state (evaluate), its operations applied.
template<TaskKind Kind>
struct NumericEvaluation
{
    using Value = ygg::float_t;

    const StateContext<Kind>* context;

    Value number(ygg::float_t value) const { return value; }

    Value operation(formalism::ArithmeticOperatorKind operation, Value left, Value right) const { return formalism::apply(operation, left, right); }

    template<typename Leaf>
    Value leaf(const Leaf& part) const
    { return evaluate(part, *context); }
};

/// An expression's value in a state where values may depend on durations not fixed yet (its scope: context.symbolic()):
/// the node of the scope's pool it is (a number node where it reads no duration). ?duration, fluent terms and total-cost read through the scope.
template<TaskKind Kind>
struct SymbolicEvaluation
{
    using Value = SymbolicNodePosition;

    const StateContext<Kind>* context;

    Value number(ygg::float_t value) const { return context->symbolic()->number(value); }

    Value operation(formalism::ArithmeticOperatorKind operation, const Value& left, const Value& right) const
    { return context->symbolic()->apply(operation, left, right); }

    template<typename Leaf>
    Value leaf(const Leaf& part) const
    {
        auto& scope = *context->symbolic();
        if constexpr (std::same_as<Leaf, formalism::FunctionTermView<GroundTag, formalism::FluentTag>>)
            return scope.parent_value(urd::record(context->timeline()), part.index(), context->numeric_storage().get(part.index()));
        else if constexpr (std::same_as<Leaf, formalism::Duration>)
            return scope.duration();
        else if constexpr (std::same_as<Leaf, formalism::FunctionTermView<GroundTag, formalism::TotalCostTag>>)
            // Its accumulator's and the part that depends on durations not fixed yet.
            return scope.total_cost(context->accumulators().total_cost);
        else if constexpr (std::same_as<Leaf, formalism::FunctionTermView<GroundTag, formalism::TotalTimeTag>>)
            return number(context->accumulators().total_time);
        else
            return number(evaluate(part, *context));
    }
};

template<typename Value, TaskKind Kind>
Value evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<Kind>& context)
{
    if constexpr (std::same_as<Value, SymbolicNodePosition>)
    {
        auto algebra = SymbolicEvaluation<Kind> { &context };
        return formalism::fold<GroundTag>(element, algebra);
    }
    else
    {
        auto algebra = NumericEvaluation<Kind> { &context };
        return formalism::fold<GroundTag>(element, algebra);
    }
}

template<TaskKind Kind, formalism::FactKind T>
ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, T> element, const StateContext<Kind>& context)
{
    // An auxiliary effect increases total-cost (PDDL: total-time is the plan's duration, no effect's).
    if constexpr (std::same_as<T, formalism::TotalCostTag>)
        return formalism::apply(element.operation(), context.accumulators().total_cost, evaluate(element.fexpr(), context));
    else
        return formalism::apply(element.operation(), evaluate(element.fterm(), context), evaluate(element.fexpr(), context));
}

/**
 * is_applicable_if_fires
 */

template<TaskKind Kind>
bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                            const StateContext<Kind>& context,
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
                            const StateContext<Kind>& context,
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
bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const StateContext<Kind>& context)
{ return context.atom_storage().test(element.atom().index()) == element.polarity(); }

template<TaskKind Kind, formalism::FactKind T>
bool is_applicable(formalism::LiteralListView<GroundTag, T> elements, const StateContext<Kind>& context)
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

template<TaskKind Kind>
bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const StateContext<Kind>& context)
{
    if (auto* scope = context.symbolic(); scope != nullptr)
    {
        const auto left = evaluate<SymbolicNodePosition>(element.left_operand(), context);
        const auto right = evaluate<SymbolicNodePosition>(element.right_operand(), context);
        return scope->apply(element.operation(), left, right, context.undecided());
    }
    return evaluate(std::move(element), context);
}

template<TaskKind Kind>
bool is_applicable(formalism::BooleanOperatorListView<GroundTag> elements, const StateContext<Kind>& context)
{
    return std::all_of(elements.begin(), elements.end(), [&](auto&& arg) { return is_applicable(arg, context); });
}

template<TaskKind Kind>
bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element,
                   const StateContext<Kind>& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families)
{
    const auto fterm_index = element.fterm().index();
    if (ref_fluent_effect_families.size() <= fterm_index.value)
        ref_fluent_effect_families.resize(fterm_index.value + 1, formalism::EffectFamily::None);

    // Check non-conflicting effects
    const auto family = formalism::effect_family(element.operation());
    if (!formalism::is_compatible_effect_family(family, ref_fluent_effect_families[fterm_index.value]))
        return false;  /// incompatible effects

    ref_fluent_effect_families[fterm_index.value] = family;

    // Check fterm is well-defined in context (a value that depends on a duration is)
    auto* scope = context.symbolic();
    if (element.operation() != formalism::NumericEffectOperatorKind::Assign && !context.has_value(fterm_index))
        return false;  /// target function is undefined and operator is not assign

    // Check fexpr is well-defined in context
    if (scope != nullptr)
    {
        const auto operand = evaluate<SymbolicNodePosition>(element.fexpr(), context);
        const auto number = context.symbolic()->number_of(operand);
        return !number.has_value() || !std::isnan(*number);
    }
    return !std::isnan(evaluate(element.fexpr(), context));
}

template<TaskKind Kind>
bool is_applicable(formalism::NumericEffectOperatorListView<GroundTag, formalism::FluentTag> elements,
                   const StateContext<Kind>& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families)
{
    return std::all_of(elements.begin(), elements.end(), [&](auto&& arg) { return is_applicable(arg, context, ref_fluent_effect_families); });
}

template<TaskKind Kind>
bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<Kind>& context)
{
    // Check fexpr is well-defined in context (an increment that depends on a duration not fixed yet is).
    if (context.symbolic() != nullptr)
    {
        const auto operand = evaluate<SymbolicNodePosition>(element.fexpr(), context);
        const auto number = context.symbolic()->number_of(operand);
        return !number.has_value() || !std::isnan(*number);
    }
    return !std::isnan(evaluate(element.fexpr(), context));
}

// GroundConjunctiveCondition

template<TaskKind Kind>
bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<Kind>& context)
{
    return is_applicable(element.template literals<formalism::StaticTag>(), context)                            //
           && is_applicable<formalism::PositiveTag>(element.template facts<formalism::PositiveTag>(), context)  //
           && is_applicable<formalism::NegativeTag>(element.template facts<formalism::NegativeTag>(), context)  //
           && is_applicable(element.template literals<formalism::DerivedTag>(), context)                        //
           && is_applicable(element.numeric_constraints(), context);
}

// GroundConjunctiveEffect

template<TaskKind Kind>
bool is_applicable(formalism::ConjunctiveEffectView<GroundTag> element,
                   const StateContext<Kind>& context,
                   formalism::EffectFamilyList& ref_fluent_effect_families)
{
    return is_applicable(element.numeric_effects(), context, ref_fluent_effect_families)
           && (!element.total_cost_effect().has_value() || is_applicable(element.total_cost_effect().value(), context));
}

// GroundAction

template<TaskKind Kind>
bool is_applicable(formalism::ActionVariantView<GroundTag> element, const StateContext<Kind>& context, formalism::EffectFamilyList& out_fluent_effect_families)
{
    return is_applicable(formalism::condition_of(element), context)
           && is_applicable_if_fires(formalism::effects_of(element), context, out_fluent_effect_families);
}

// GroundAxiom

template<TaskKind Kind>
bool is_applicable(formalism::AxiomView<GroundTag> element, const StateContext<Kind>& context)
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
{ return is_statically_applicable(element.template literals<formalism::StaticTag>(), static_state); }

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

template<TaskKind Kind>
bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<Kind>& context)
{
    return is_applicable<formalism::PositiveTag>(element.template facts<formalism::PositiveTag>(), context)     //
           && is_applicable<formalism::NegativeTag>(element.template facts<formalism::NegativeTag>(), context)  //
           && is_applicable(element.template literals<formalism::DerivedTag>(), context)                        //
           && is_applicable(element.numeric_constraints(), context);
}

/**
 * is_consistent
 */

// GroundConjunctiveCondition

inline bool is_consistent(formalism::ConjunctiveConditionView<GroundTag> element,
                          urd::Store<urd::map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>>& fluent_assign,
                          urd::Store<urd::map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>>& derived_assign)
{
    for (const auto fact : element.template facts<formalism::PositiveTag>())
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

    for (const auto fact : element.template facts<formalism::NegativeTag>())
    {
        const auto var = fact.variable().index();
        const auto val = fact.value();

        if (const auto it = fluent_assign.find(var); it != fluent_assign.end())
        {
            if (it->second == val)
                return false;
        }
    }

    for (const auto literal : element.template literals<formalism::DerivedTag>())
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
                          urd::Store<urd::map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>>& out_fluent_assign,
                          urd::Store<urd::map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>>& out_derived_assign)
{
    out_fluent_assign.clear();
    out_derived_assign.clear();
    return is_consistent(formalism::condition_of(element), out_fluent_assign, out_derived_assign);
}

// GroundAxiom

inline bool is_consistent(formalism::AxiomView<GroundTag> element,
                          urd::Store<urd::map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>>& out_fluent_assign,
                          urd::Store<urd::map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>>& out_derived_assign)
{
    out_fluent_assign.clear();
    out_derived_assign.clear();
    return is_consistent(element.body(), out_fluent_assign, out_derived_assign);
}

}

#ifndef TYR_HEADER_INSTANTIATION

namespace tyr::planning
{
extern template bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<LiftedTag>& context);
extern template bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalCostTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalCostTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalTimeTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::TotalTimeTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::Duration element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::Duration element, const StateContext<GroundTag>& context);

extern template SymbolicNodePosition evaluate<SymbolicNodePosition>(formalism::FunctionExpressionView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template SymbolicNodePosition evaluate<SymbolicNodePosition>(formalism::FunctionExpressionView<GroundTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<GroundTag>& context);

extern template bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element, const StateContext<GroundTag>& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<GroundTag>& context);

/**
 * is_applicable_if_fires
 */

extern template bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                                            const StateContext<LiftedTag>& context,
                                            formalism::EffectFamilyList& ref_fluent_effect_families);
extern template bool is_applicable_if_fires(formalism::ConditionalEffectView<GroundTag> element,
                                            const StateContext<GroundTag>& context,
                                            formalism::EffectFamilyList& ref_fluent_effect_families);

extern template bool is_applicable_if_fires(formalism::ConditionalEffectListView<GroundTag> elements,
                                            const StateContext<LiftedTag>& context,
                                            formalism::EffectFamilyList& out_fluent_effect_families);
extern template bool is_applicable_if_fires(formalism::ConditionalEffectListView<GroundTag> elements,
                                            const StateContext<GroundTag>& context,
                                            formalism::EffectFamilyList& out_fluent_effect_families);

/**
 * is_applicable
 */

extern template bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const StateContext<GroundTag>& context);

extern template bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const StateContext<GroundTag>& context);

extern template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::StaticTag> elements, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::DerivedTag> elements, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::StaticTag> elements, const StateContext<GroundTag>& context);
extern template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::DerivedTag> elements, const StateContext<GroundTag>& context);

extern template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<GroundTag>& context);
extern template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactView<formalism::FluentTag> element, const StateContext<GroundTag>& context);

extern template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<LiftedTag>& context);
extern template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<LiftedTag>& context);
extern template bool is_applicable<formalism::PositiveTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<GroundTag>& context);
extern template bool is_applicable<formalism::NegativeTag>(formalism::FDRFactListView<formalism::FluentTag> elements, const StateContext<GroundTag>& context);

extern template bool is_applicable(formalism::BooleanOperatorListView<GroundTag> elements, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::BooleanOperatorListView<GroundTag> elements, const StateContext<GroundTag>& context);

extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element,
                                   const StateContext<LiftedTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);
extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element,
                                   const StateContext<GroundTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);

extern template bool is_applicable(formalism::NumericEffectOperatorListView<GroundTag, formalism::FluentTag> elements,
                                   const StateContext<LiftedTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);
extern template bool is_applicable(formalism::NumericEffectOperatorListView<GroundTag, formalism::FluentTag> elements,
                                   const StateContext<GroundTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);

extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::TotalCostTag> element, const StateContext<GroundTag>& context);

// GroundConjunctiveCondition

extern template bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<GroundTag>& context);

// GroundConjunctiveEffect

extern template bool is_applicable(formalism::ConjunctiveEffectView<GroundTag> element,
                                   const StateContext<LiftedTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);
extern template bool is_applicable(formalism::ConjunctiveEffectView<GroundTag> element,
                                   const StateContext<GroundTag>& context,
                                   formalism::EffectFamilyList& ref_fluent_effect_families);

// GroundAction

extern template bool
is_applicable(formalism::ActionVariantView<GroundTag> element, const StateContext<LiftedTag>& context, formalism::EffectFamilyList& out_fluent_effect_families);
extern template bool
is_applicable(formalism::ActionVariantView<GroundTag> element, const StateContext<GroundTag>& context, formalism::EffectFamilyList& out_fluent_effect_families);

// GroundAxiom

extern template bool is_applicable(formalism::AxiomView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::AxiomView<GroundTag> element, const StateContext<GroundTag>& context);

/**
 * is_dynamically_applicable
 */

// GroundConjunctiveCondition

extern template bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template bool is_dynamically_applicable(formalism::ConjunctiveConditionView<GroundTag> element, const StateContext<GroundTag>& context);
}

#endif

#endif
