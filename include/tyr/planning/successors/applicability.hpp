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
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_index.hpp"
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
#include "tyr/planning/successors/symbolic.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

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
ygg::float_t evaluate(ygg::float_t element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element, const StateContext<Kind>& context);

template<TaskKind Kind>
bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::Duration element, const StateContext<Kind>& context);

/// (is-violated name): the violations of the preference if the plan ends in the state (closed under the axioms).
template<TaskKind Kind>
ygg::float_t evaluate(formalism::PreferenceView element, const StateContext<Kind>& context);

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<Kind>& context);

/// The value of an expression where it may read ?duration or a value that depends on a duration not fixed yet: through
/// the context's symbolic scope (which it must have), a number where it reads none.
template<TaskKind Kind>
SymbolicTerm evaluate_symbolic(formalism::FunctionExpressionView<GroundTag> element, const StateContext<Kind>& context);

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
bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<Kind>& context);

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
bool is_applicable(formalism::ActionView<GroundTag> element, const StateContext<Kind>& context, formalism::EffectFamilyList& out_fluent_effect_families);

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

bool is_statically_applicable(formalism::ActionView<GroundTag> element, const StaticState& static_state);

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

bool is_consistent(formalism::ActionView<GroundTag> element,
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
ygg::float_t evaluate(ygg::float_t element, const StateContext<Kind>&)
{ return element; }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element, const StateContext<Kind>& context)
{ return formalism::apply(element.operation(), evaluate(element.operand(), context)); }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element, const StateContext<Kind>& context)
{ return formalism::apply(element.operation(), evaluate(element.left_operand(), context), evaluate(element.right_operand(), context)); }

template<TaskKind Kind>
bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<Kind>& context)
{ return formalism::apply(element.operation(), evaluate(element.left_operand(), context), evaluate(element.right_operand(), context)); }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element, const StateContext<Kind>& context)
{
    const auto child_fexprs = element.operands();

    return std::accumulate(std::next(child_fexprs.begin()),  // Start from the second expression
                           child_fexprs.end(),
                           evaluate(child_fexprs.front(), context),
                           [&](const auto& value, const auto& child_expr)
                           { return formalism::apply(element.operation(), value, evaluate(child_expr, context)); });
}

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<Kind>& context)
{ return context.task().static_state().get(element); }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<Kind>& context)
{ return context.numeric_storage().get(element.index()); }

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<Kind>& context)
{
    const auto& accumulators = context.accumulators();
    return context.task().is_total_time(element.function().index()) ? accumulators.total_time : accumulators.total_cost;
}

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

template<TaskKind Kind>
ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<Kind>& context)
{
    return visit([&](auto&& arg) { return evaluate(arg, context); }, element);
}

template<TaskKind Kind>
SymbolicTerm evaluate_symbolic(formalism::FunctionExpressionView<GroundTag> element, const StateContext<Kind>& context)
{
    auto& scope = *context.symbolic();
    return std::visit(
        [&]<typename E>(const E& part) -> SymbolicTerm
        {
            if constexpr (std::same_as<E, ygg::float_t>)
            {
                return SymbolicTerm { true, part, 0 };
            }
            else if constexpr (std::same_as<E, formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                return scope.arithmetic(part.operation(), SymbolicTerm { true, 0, 0 }, evaluate_symbolic(part.operand(), context));
            }
            else if constexpr (std::same_as<E, formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                const auto left = evaluate_symbolic(part.left_operand(), context);
                const auto right = evaluate_symbolic(part.right_operand(), context);
                return scope.arithmetic(part.operation(), left, right);
            }
            else if constexpr (std::same_as<E, formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                const auto operands = part.operands();
                auto result = evaluate_symbolic(operands.front(), context);
                for (auto it = std::next(operands.begin()); it != operands.end(); ++it)
                    result = scope.arithmetic(part.operation(), result, evaluate_symbolic(*it, context));
                return result;
            }
            else if constexpr (std::same_as<E, formalism::FunctionTermView<GroundTag, formalism::FluentTag>>)
            {
                return scope.fluent(static_cast<std::uint32_t>(part.index().value), context.numeric_storage().get(part.index()));
            }
            else if constexpr (std::same_as<E, formalism::Duration>)
            {
                return scope.duration();
            }
            else if constexpr (std::same_as<E, formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag>>)
            {
                // total-time: a number; total-cost: its accumulator's and the part that depends on durations not fixed yet.
                if (context.task().is_total_time(part.function().index()))
                    return SymbolicTerm { true, context.accumulators().total_time, 0 };
                return scope.auxiliary(static_cast<std::uint32_t>(part.index().value), context.accumulators().total_cost);
            }
            else
            {
                // A static function term: a number.
                return SymbolicTerm { true, evaluate(part, context), 0 };
            }
        },
        element);
}

template<TaskKind Kind, formalism::FactKind T>
ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, T> element, const StateContext<Kind>& context)
{
    // An auxiliary effect increases total-cost (PDDL: total-time is the plan's duration, no effect's).
    if constexpr (std::same_as<T, formalism::AuxiliaryTag>)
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
    if (effect.numeric_effects().empty() && !effect.auxiliary_numeric_effect().has_value())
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
        const auto left = evaluate_symbolic(element.left_operand(), context);
        const auto right = evaluate_symbolic(element.right_operand(), context);
        return scope->holds(element.operation(), left, right);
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
        const auto operand = evaluate_symbolic(element.fexpr(), context);
        return !operand.constant || !std::isnan(operand.value);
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
bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<Kind>& context)
{
    // Check fexpr is well-defined in context (an increment that depends on a duration not fixed yet is).
    if (context.symbolic() != nullptr)
    {
        const auto operand = evaluate_symbolic(element.fexpr(), context);
        return !operand.constant || !std::isnan(operand.value);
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
           && (!element.auxiliary_numeric_effect().has_value() || is_applicable(element.auxiliary_numeric_effect().value(), context));
}

// GroundAction

template<TaskKind Kind>
bool is_applicable(formalism::ActionView<GroundTag> element, const StateContext<Kind>& context, formalism::EffectFamilyList& out_fluent_effect_families)
{ return is_applicable(element.condition(), context) && is_applicable_if_fires(element.effects(), context, out_fluent_effect_families); }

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

inline bool is_statically_applicable(formalism::ActionView<GroundTag> element, const StaticState& static_state)
{ return is_statically_applicable(element.condition(), static_state); }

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

inline bool is_consistent(formalism::ActionView<GroundTag> element,
                          urd::Store<urd::map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>>& out_fluent_assign,
                          urd::Store<urd::map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>>& out_derived_assign)
{
    out_fluent_assign.clear();
    out_derived_assign.clear();
    return is_consistent(element.condition(), out_fluent_assign, out_derived_assign);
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
extern template ygg::float_t evaluate(ygg::float_t element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(ygg::float_t element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element,
                                      const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element,
                                      const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element,
                                      const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element,
                                      const StateContext<GroundTag>& context);

extern template bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<LiftedTag>& context);
extern template bool evaluate(formalism::BinaryOperatorView<GroundTag, formalism::BooleanOperatorKind> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element,
                                      const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind> element,
                                      const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::Duration element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::Duration element, const StateContext<GroundTag>& context);

extern template SymbolicTerm evaluate_symbolic(formalism::FunctionExpressionView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template SymbolicTerm evaluate_symbolic(formalism::FunctionExpressionView<GroundTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::FunctionExpressionView<GroundTag> element, const StateContext<GroundTag>& context);

extern template bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::BooleanOperatorView<GroundTag> element, const StateContext<GroundTag>& context);

extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<LiftedTag>& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::FluentTag> element, const StateContext<GroundTag>& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<GroundTag>& context);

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

extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<LiftedTag>& context);
extern template bool is_applicable(formalism::NumericEffectView<GroundTag, formalism::AuxiliaryTag> element, const StateContext<GroundTag>& context);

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
is_applicable(formalism::ActionView<GroundTag> element, const StateContext<LiftedTag>& context, formalism::EffectFamilyList& out_fluent_effect_families);
extern template bool
is_applicable(formalism::ActionView<GroundTag> element, const StateContext<GroundTag>& context, formalism::EffectFamilyList& out_fluent_effect_families);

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
