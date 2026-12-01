// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "loki_to_tyr.hpp"

#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <algorithm>
#include <functional>
#include <loki/formalism/repository.hpp>
#include <loki/formalism/views.hpp>
#include <stdexcept>
#include <unordered_set>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <variant>
#include <vector>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::formalism
{
namespace lf = loki::formalism;

namespace
{
/// A visitor made of one lambda per alternative.
template<typename... Fs>
struct Overloaded : Fs...
{
    using Fs::operator()...;
};

/// Whether a loki function expression reads ?duration.
bool mentions_duration(loki::formalism::FunctionExpressionView expression)
{
    return std::visit(
        [&]<typename E>(const E& part)
        {
            if constexpr (std::is_same_v<E, loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::DurationTag>>>)
            {
                return true;
            }
            else if constexpr (std::is_same_v<E, loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::BinaryTag>>>)
            {
                return mentions_duration(part.left()) || mentions_duration(part.right());
            }
            else if constexpr (std::is_same_v<E, loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::MultiTag>>>)
            {
                return std::ranges::any_of(part.args(), [](const auto arg) { return mentions_duration(arg); });
            }
            else if constexpr (std::is_same_v<E, loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::UnaryTag>>>)
            {
                return mentions_duration(part.expression());
            }
            else
            {
                return false;
            }
        },
        expression);
}

/// loki's comparator as tyr's.
BooleanOperatorKind comparator_of(loki::formalism::BinaryComparator comparator)
{
    switch (comparator)
    {
        case loki::formalism::BinaryComparator::Eq:
            return BooleanOperatorKind::Eq;
        case loki::formalism::BinaryComparator::Ne:
            return BooleanOperatorKind::Ne;
        case loki::formalism::BinaryComparator::Le:
            return BooleanOperatorKind::Le;
        case loki::formalism::BinaryComparator::Lt:
            return BooleanOperatorKind::Lt;
        case loki::formalism::BinaryComparator::Ge:
            return BooleanOperatorKind::Ge;
        case loki::formalism::BinaryComparator::Gt:
            return BooleanOperatorKind::Gt;
    }
    throw std::logic_error("comparator_of: unknown comparator.");
}

/// Calls `f(at_end, bounds, e)` for each duration constraint of a durative action that bounds ?duration by
/// an expression without it: (op ?duration e) or (op e ?duration), conjoined, possibly timed (at end: evaluated when the
/// action ends; otherwise when it starts), `bounds` what the comparison bounds of ?duration (bounds_of). loki splits a
/// != into its < and > variants, so none is left. Any other duration constraint (?duration in an expression, on both
/// sides) is a numeric constraint over ?duration: `general(at_end, constraint)`.
template<typename F, typename G>
void for_each_duration_bound(loki::formalism::DurativeActionView action, const F& f, const G& general)
{
    using NumericConstraint = loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>>;
    using DurationExpression = loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::DurationTag>>;
    using Comparator = loki::formalism::BinaryComparator;
    std::function<void(loki::formalism::ConditionView, bool)> visit = [&](loki::formalism::ConditionView condition, bool at_end)
    {
        std::visit(
            [&]<typename C>(const C& part)
            {
                if constexpr (std::is_same_v<C, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::AndTag>>>)
                {
                    for (const auto nested : part.conditions())
                        visit(nested, at_end);
                }
                else if constexpr (std::is_same_v<C, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::TimedTag>>>)
                {
                    visit(part.condition(), part.time() == loki::formalism::TimeSpecifier::End);
                }
                else if constexpr (std::is_same_v<C, NumericConstraint>)
                {
                    const auto left = std::holds_alternative<DurationExpression>(part.left());
                    const auto right = std::holds_alternative<DurationExpression>(part.right());
                    if ((!left && !right) || (left && mentions_duration(part.right())) || (right && mentions_duration(part.left()))
                        || part.comparator() == Comparator::Ne)
                    {
                        general(at_end, part);
                        return;
                    }
                    // The comparison as ?duration op bound.
                    const auto comparator = comparator_of(part.comparator());
                    f(at_end, bounds_of(left ? comparator : flipped(comparator)), left ? part.right() : part.left());
                }
                else
                {
                    throw std::invalid_argument("A duration constraint that is no comparison of ?duration.");
                }
            },
            condition);
    };
    if (action.duration().has_value())
        visit(action.duration().value(), false);
}

/// Whether every timed part of the condition is timed at `time`.
bool timed_only_at(loki::formalism::ConditionView condition, loki::formalism::TimeSpecifier time)
{
    return std::visit(
        [&]<typename ConditionT>(const ConditionT& part)
        {
            if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::AndTag>>>)
                return std::ranges::all_of(part.conditions(), [&](const auto nested) { return timed_only_at(nested, time); });
            else if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::TimedTag>>>)
                return part.time() == time;
            else
                return true;
        },
        condition);
}
}

/**
 * Prepare common
 */
void LokiToTyrTranslator::prepare(loki::formalism::FunctionSkeletonView function_skeleton)
{
    prepare(function_skeleton.parameters());
    prepare(function_skeleton.type());
}

void LokiToTyrTranslator::prepare(loki::formalism::ObjectView object) { prepare(object.types()); }

void LokiToTyrTranslator::prepare(loki::formalism::ParameterView parameter) { prepare(parameter.variable()); }

void LokiToTyrTranslator::prepare(loki::formalism::PredicateView predicate) { prepare(predicate.parameters()); }

void LokiToTyrTranslator::prepare(loki::formalism::RequirementView) {}

namespace
{
/// Loki's requirement as tyr's.
RequirementKind requirement_of(loki::formalism::RequirementKind kind)
{
    switch (kind)
    {
        case loki::formalism::RequirementKind::Strips:
            return RequirementKind::Strips;
        case loki::formalism::RequirementKind::Typing:
            return RequirementKind::Typing;
        case loki::formalism::RequirementKind::NegativePreconditions:
            return RequirementKind::NegativePreconditions;
        case loki::formalism::RequirementKind::DisjunctivePreconditions:
            return RequirementKind::DisjunctivePreconditions;
        case loki::formalism::RequirementKind::Equality:
            return RequirementKind::Equality;
        case loki::formalism::RequirementKind::ExistentialPreconditions:
            return RequirementKind::ExistentialPreconditions;
        case loki::formalism::RequirementKind::UniversalPreconditions:
            return RequirementKind::UniversalPreconditions;
        case loki::formalism::RequirementKind::QuantifiedPreconditions:
            return RequirementKind::QuantifiedPreconditions;
        case loki::formalism::RequirementKind::Adl:
            return RequirementKind::Adl;
        case loki::formalism::RequirementKind::ConditionalEffects:
            return RequirementKind::ConditionalEffects;
        case loki::formalism::RequirementKind::Fluents:
            return RequirementKind::Fluents;
        case loki::formalism::RequirementKind::NumericFluents:
            return RequirementKind::NumericFluents;
        case loki::formalism::RequirementKind::ActionCosts:
            return RequirementKind::ActionCosts;
        case loki::formalism::RequirementKind::DurativeActions:
            return RequirementKind::DurativeActions;
        case loki::formalism::RequirementKind::DerivedPredicates:
            return RequirementKind::DerivedPredicates;
        case loki::formalism::RequirementKind::NonDeterministic:
            return RequirementKind::NonDeterministic;
        case loki::formalism::RequirementKind::ProbabilisticEffects:
            return RequirementKind::ProbabilisticEffects;
        case loki::formalism::RequirementKind::DurationInequalities:
            return RequirementKind::DurationInequalities;
        case loki::formalism::RequirementKind::TimedInitialLiterals:
            return RequirementKind::TimedInitialLiterals;
        case loki::formalism::RequirementKind::Rewards:
            return RequirementKind::Rewards;
        case loki::formalism::RequirementKind::Preferences:
            return RequirementKind::Preferences;
        case loki::formalism::RequirementKind::Constraints:
            return RequirementKind::Constraints;
        case loki::formalism::RequirementKind::Mdp:
            return RequirementKind::Mdp;
        case loki::formalism::RequirementKind::TrajectoryFormulas:
            return RequirementKind::TrajectoryFormulas;
    }
    throw std::invalid_argument("invalid loki::formalism::RequirementKind");
}

/// The requirements a domain or a task declares, as loki set them from what it uses (inferred anew for a translated one).
template<typename Requirements, typename Out>
void translate_requirements(Requirements requirements, Out& out)
{
    out.clear();
    for (const auto requirement : requirements)
        out.push_back(requirement_of(requirement.kind()));
}
}

void LokiToTyrTranslator::prepare(loki::formalism::TypeView type) { prepare(type.bases()); }

void LokiToTyrTranslator::prepare(loki::formalism::VariableView) {}

/**
 * Prepare lifted
 */

void LokiToTyrTranslator::prepare(loki::formalism::TermView term)
{
    std::visit([&](auto&& arg) { return this->prepare(arg); }, term);
}

void LokiToTyrTranslator::prepare(loki::formalism::AtomView atom)
{
    prepare(atom.predicate());
    prepare(atom.terms());
}

void LokiToTyrTranslator::prepare(loki::formalism::LiteralView literal) { prepare(literal.atom()); }

void LokiToTyrTranslator::prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::NumberTag>>) {}

void LokiToTyrTranslator::prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::BinaryTag>> function_expression)
{
    prepare(function_expression.left());
    prepare(function_expression.right());
}

void LokiToTyrTranslator::prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::MultiTag>> function_expression)
{ this->prepare(function_expression.args()); }

void LokiToTyrTranslator::prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::UnaryTag>> function_expression)
{ this->prepare(function_expression.expression()); }

void LokiToTyrTranslator::prepare(loki::formalism::FunctionTermView function_expression)
{
    m_fexpr_functions.insert(function_expression.function().name().str());
    prepare(function_expression.function());
    prepare(function_expression.terms());
}

void LokiToTyrTranslator::prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::DurationTag>> /*function_expression*/) {}

FunctionExpression<LiftedTag>
LokiToTyrTranslator::translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::DurationTag>> /*element*/,
                                      Builder& /*builder*/,
                                      Repository& /*context*/)
{ return FunctionExpression<LiftedTag>(Duration {}); }

FunctionExpression<GroundTag>
LokiToTyrTranslator::translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::DurationTag>> /*element*/,
                                        Builder& /*builder*/,
                                        Repository& /*context*/)
{ return FunctionExpression<GroundTag>(Duration {}); }

void LokiToTyrTranslator::prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::IsViolatedTag>> /*function_expression*/) {}

/// is-violated is read by a metric alone (loki checks it), whose expressions are ground.
FunctionExpression<LiftedTag>
LokiToTyrTranslator::translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::IsViolatedTag>> /*element*/,
                                      Builder& /*builder*/,
                                      Repository& /*context*/)
{ throw std::logic_error("is-violated outside a metric."); }

FunctionExpression<GroundTag>
LokiToTyrTranslator::translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::IsViolatedTag>> element,
                                        Builder& builder,
                                        Repository& context)
{ return FunctionExpression<GroundTag>(translate_preference(element.name().str(), builder, context)); }

void LokiToTyrTranslator::prepare(loki::formalism::FunctionExpressionView function_expression)
{
    std::visit([&](auto&& arg) { return this->prepare(arg); }, function_expression);
}

void LokiToTyrTranslator::prepare(loki::formalism::ConditionView condition)
{
    std::visit(
        [&]<typename T>(const T& part)
        {
            if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::AndTag>>>)
            {
                for (const auto& nested : part.conditions())
                    prepare(nested);
            }
            else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::LiteralTag>>>)
            {
                prepare(part.literal());
            }
            else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>>>)
            {
                prepare(part.left());
                prepare(part.right());
            }
            else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::TimedTag>>>
                               || std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::PreferenceTag>>>)
            {
                prepare(part.condition());
            }
            else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::ForallTag>>>)
            {
                // A universal preference's: loki leaves a hard condition conjunctive.
                prepare(part.parameters());
                prepare(part.condition());
            }
            else
            {
                throw std::logic_error("A condition that is no conjunction of literals, numeric constraints and preferences: loki normalizes them.");
            }
        },
        condition);
}

void LokiToTyrTranslator::prepare(loki::formalism::EffectView effect)
{
    std::function<void(loki::formalism::EffectView)> prepare_effect = [&](loki::formalism::EffectView current)
    {
        std::visit(
            [&]<typename T>(const T& part)
            {
                if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::AndTag>>>)
                {
                    for (const auto& nested : part.effects())
                        prepare_effect(nested);
                }
                else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::ForallTag>>>)
                {
                    prepare(part.parameters());
                    prepare_effect(part.effect());
                }
                else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::WhenTag>>>)
                {
                    prepare(part.condition());
                    prepare_effect(part.effect());
                }
                else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::LiteralTag>>>)
                {
                    const auto literal = part.literal();
                    prepare(literal);
                    m_fluent_predicates.insert(literal.atom().predicate().name().str());
                }
                else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::NumericTag>>>)
                {
                    m_effect_function_skeletons.insert(part.function().function().name().str());
                    prepare(part.expression());
                }
                else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::OneOfTag>>>)
                {
                    for (const auto& alternative : part.effects())
                        prepare_effect(alternative);
                }
                else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::ProbabilisticTag>>>)
                {
                    for (const auto& alternative : part.alternatives())
                        prepare_effect(alternative.effect());
                }
                else if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::TimedTag>>>)
                {
                    prepare_effect(part.effect());
                }
                else
                {
                    throw std::invalid_argument("tyr supports only literal, numeric, forall, when, oneof, probabilistic and timed effects.");
                }
            },
            current);
    };

    prepare_effect(effect);
}

void LokiToTyrTranslator::prepare(loki::formalism::ActionView action)
{
    prepare(action.parameters());
    prepare(action.precondition());
    prepare(action.effect());
}

void LokiToTyrTranslator::prepare(loki::formalism::DurativeActionView action)
{
    prepare(action.parameters());
    for_each_duration_bound(
        action,
        [&](bool, ComparatorBounds, loki::formalism::FunctionExpressionView bound) { prepare(bound); },
        [&](bool, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>> constraint)
        {
            prepare(constraint.left());
            prepare(constraint.right());
        });
    if (action.condition().has_value())
        prepare(action.condition().value());
    if (action.effect().has_value())
        prepare(action.effect().value());
}

void LokiToTyrTranslator::prepare(loki::formalism::AxiomView axiom)
{
    prepare(axiom.parameters());
    prepare(axiom.head());
    prepare(axiom.condition());

    m_derived_predicates.insert(axiom.head().atom().predicate().name().str());
}

void LokiToTyrTranslator::prepare(loki::formalism::InitialFunctionValueView function_value) { prepare(function_value.function()); }

void LokiToTyrTranslator::prepare(loki::formalism::ConstraintView constraint)
{
    std::visit(
        [&]<typename N>(const N& node)
        {
            if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::StateTag>>>)
                prepare(node.condition());
            else if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::AndTag>>> || std::is_same_v<N, lf::EntityView<lf::Constraint<lf::OrTag>>>
                               || std::is_same_v<N, lf::EntityView<lf::Constraint<lf::ModalTag>>>)
            {
                for (const auto operand : node.constraints())
                    prepare(operand);
            }
            else if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::ForallTag>>>
                               || std::is_same_v<N, lf::EntityView<lf::Constraint<lf::ExistsTag>>>)
            {
                prepare(node.parameters());
                prepare(node.constraint());
            }
            else
            {
                prepare(node.constraint());
            }
        },
        constraint);
}

void LokiToTyrTranslator::prepare(loki::formalism::MetricView metric) { prepare(metric.expression()); }

void LokiToTyrTranslator::prepare(loki::formalism::DomainView domain)
{
    m_temporal = !domain.durative_actions().empty();
    if (const auto constraints = domain.constraints())
        prepare(constraints.value());
    prepare(domain.requirements());
    prepare(domain.types());
    prepare(domain.constants());
    prepare(domain.predicates());
    prepare(domain.functions());
    prepare(domain.actions());
    prepare(domain.durative_actions());
    prepare(domain.axioms());
}

void LokiToTyrTranslator::prepare(loki::formalism::TaskView problem)
{
    prepare(problem.domain());
    if (const auto constraints = problem.constraints())
        prepare(constraints.value());
    for (const auto effect : problem.initial_effects())
        prepare(loki::formalism::EffectView(effect));
    prepare(problem.requirements());
    prepare(problem.objects());
    prepare(problem.initial_literals());
    for (const auto timed_literal : problem.timed_initial_literals())
        prepare(timed_literal.literal());
    prepare(problem.initial_function_values());
    prepare(problem.goal());
    prepare(problem.metric());
    prepare(problem.predicates());
    prepare(problem.axioms());
}

/**
 * Common translations.
 */

void LokiToTyrTranslator::ParameterPositionMapping::push_parameters(const urd::flat_vector<urd::index<Variable>>& parameters)
{
    for (const auto parameter : parameters)
    {
        map.emplace(parameter, map.size());
        variables.push_back(parameter);
    }
}

void LokiToTyrTranslator::ParameterPositionMapping::pop_parameters(const urd::flat_vector<urd::index<Variable>>& parameters)
{
    for (const auto parameter : parameters)
        map.erase(parameter);
    variables.resize(variables.size() - parameters.size());
}

ParameterPosition LokiToTyrTranslator::ParameterPositionMapping::lookup_parameter_position(urd::index<Variable> variable) { return map.at(variable); }

FunctionViewVariant LokiToTyrTranslator::translate_common(loki::formalism::FunctionSkeletonView element, Builder& builder, Repository& context)
{
    auto build_function = [&]<typename Tag>(Tag) -> FunctionViewVariant
    {
        auto function = checkout<Function<Tag>>(builder);
        function->name = element.name();
        function->arity = element.parameters().size();
        return context.insert(*function, builder).first;
    };

    // The metric's accumulators: an action's cost (total-cost), and the time elapsed (total-time, of a temporal domain).
    if (element.name() == "total-cost")
        return build_function(TotalCostTag {});
    else if (m_temporal && element.name() == "total-time")
        return build_function(TotalTimeTag {});
    else if (m_effect_function_skeletons.contains(element.name().str()))
        return build_function(FluentTag {});
    else
        return build_function(StaticTag {});
}

urd::index<Object> LokiToTyrTranslator::translate_common(loki::formalism::ObjectView element, Builder& builder, Repository& context)
{
    auto object = checkout<Object>(builder);
    object->name = element.name();
    return context.insert(*object, builder).first.index();
}

urd::index<Variable> LokiToTyrTranslator::translate_common(loki::formalism::ParameterView element, Builder& builder, Repository& context)
{ return translate_common(element.variable(), builder, context); }

PredicateViewVariant LokiToTyrTranslator::translate_common(loki::formalism::PredicateView element, Builder& builder, Repository& context)
{
    auto build_predicate = [&]<typename Tag>(Tag) -> PredicateViewVariant
    {
        auto predicate = checkout<Predicate<Tag>>(builder);
        predicate->name = element.name();
        predicate->arity = element.parameters().size();
        return context.insert(*predicate, builder).first;
    };

    // A predicate an effect (or a timed initial literal: make_fluent) changes is fluent.
    if (m_fluent_predicates.count(element.name().str()) && !m_derived_predicates.count(element.name().str()))
        return build_predicate(FluentTag {});
    else if (m_derived_predicates.count(element.name().str()))
        return build_predicate(DerivedTag {});
    else
        return build_predicate(StaticTag {});
}

urd::index<Variable> LokiToTyrTranslator::translate_common(loki::formalism::VariableView element, Builder& builder, Repository& context)
{
    auto variable = checkout<Variable>(builder);
    variable->name = element.name();
    return context.insert(*variable, builder).first.index();
}

namespace
{

template<typename T, std::ranges::sized_range Range, typename Translate>
auto to_binding(urd::index_view<T, Repository> element, const Range& terms, Builder& builder, Repository& context, Translate translate)
{
    if (std::ranges::size(terms) != element.arity())
        throw std::invalid_argument("Row value count does not match relation arity.");

    auto binding = checkout<ygg::Row<T>>(builder);
    binding->relation = element;
    binding->values.reserve(std::ranges::size(terms));
    for (const auto term : terms)
        binding->values.push_back(translate(term).value);
    return context.insert(*binding, builder);
}

}

/**
 * Lifted translation.
 */
Term LokiToTyrTranslator::translate_lifted(loki::formalism::TermView element, Builder& builder, Repository& context)
{
    return std::visit(Overloaded { [&](loki::formalism::ObjectView object) { return Term(translate_common(object, builder, context)); },
                                   [&](loki::formalism::VariableView variable)
                                   { return Term(m_param_map.lookup_parameter_position(translate_common(variable, builder, context))); } },
                      element);
}

AtomViewVariant LokiToTyrTranslator::translate_lifted(loki::formalism::AtomView element, Builder& builder, Repository& context)
{
    auto predicate_view_variant = translate_common(element.predicate(), builder, context);

    return std::visit(
        [&]<FactKind Tag>(PredicateView<Tag> predicate) -> AtomViewVariant
        {
            auto parameters = checkout<Parameters>(builder);
            parameters->variables = m_param_map.variables;
            auto atom = checkout<Atom<LiftedTag, Tag>>(builder);
            atom->parameters = context.insert(*parameters, builder).first;
            atom->predicate = predicate;
            this->translate_lifted(element.terms(), builder, context, atom->terms);
            return context.insert(*atom, builder).first;
        },
        predicate_view_variant);
}

LiteralViewVariant LokiToTyrTranslator::translate_lifted(loki::formalism::LiteralView element, Builder& builder, Repository& context)
{
    auto atom_view_variant = translate_lifted(element.atom(), builder, context);

    return std::visit(
        [&]<FactKind Tag>(AtomView<LiftedTag, Tag> atom) -> LiteralViewVariant
        {
            auto literal = checkout<Literal<LiftedTag, Tag>>(builder);
            literal->atom = atom;
            literal->polarity = element.polarity();
            return context.insert(*literal, builder).first;
        },
        atom_view_variant);
}

FunctionExpression<LiftedTag>
LokiToTyrTranslator::translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::NumberTag>> element,
                                      Builder&,
                                      Repository&)
{ return FunctionExpression<LiftedTag>(static_cast<ygg::float_t>(element.value())); }

FunctionExpression<LiftedTag>
LokiToTyrTranslator::translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::BinaryTag>> element,
                                      Builder& builder,
                                      Repository& context)
{
    auto build_binary_op = [&](ArithmeticOperatorKind operation) -> FunctionExpression<LiftedTag>
    {
        auto binary = checkout<BinaryOperator<LiftedTag, ArithmeticOperatorKind>>(builder);
        binary->operation = operation;
        binary->left_operand = translate_lifted(element.left(), builder, context);
        binary->right_operand = translate_lifted(element.right(), builder, context);
        return FunctionExpression<LiftedTag>(context.insert(*binary, builder).first.index());
    };

    switch (element.operation())
    {
        case loki::formalism::BinaryArithmeticOperator::Add:
            return build_binary_op(ArithmeticOperatorKind::Add);
        case loki::formalism::BinaryArithmeticOperator::Sub:
            return build_binary_op(ArithmeticOperatorKind::Sub);
        case loki::formalism::BinaryArithmeticOperator::Mul:
            return build_binary_op(ArithmeticOperatorKind::Mul);
        case loki::formalism::BinaryArithmeticOperator::Div:
            return build_binary_op(ArithmeticOperatorKind::Div);
        default:
            throw std::runtime_error("Unexpected case");
    }
}

FunctionExpression<LiftedTag>
LokiToTyrTranslator::translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::MultiTag>> element,
                                      Builder& builder,
                                      Repository& context)
{
    auto build_multi_op = [&](ArithmeticOperatorKind operation) -> FunctionExpression<LiftedTag>
    {
        auto multi = checkout<MultiOperator<LiftedTag, ArithmeticOperatorKind>>(builder);
        multi->operation = operation;
        translate_lifted(element.args(), builder, context, multi->operands);
        return FunctionExpression<LiftedTag>(context.insert(*multi, builder).first.index());
    };

    switch (element.operation())
    {
        case loki::formalism::MultiArithmeticOperator::Add:
            return build_multi_op(ArithmeticOperatorKind::Add);
        case loki::formalism::MultiArithmeticOperator::Mul:
            return build_multi_op(ArithmeticOperatorKind::Mul);
        default:
            throw std::runtime_error("Unexpected case");
    }
}

FunctionExpression<LiftedTag>
LokiToTyrTranslator::translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::UnaryTag>> element,
                                      Builder& builder,
                                      Repository& context)
{
    auto minus = checkout<UnaryOperator<LiftedTag, ArithmeticOperatorKind>>(builder);
    minus->operation = ArithmeticOperatorKind::Sub;
    minus->operand = translate_lifted(element.expression(), builder, context);
    return FunctionExpression<LiftedTag>(context.insert(*minus, builder).first.index());
}

FunctionExpression<LiftedTag> LokiToTyrTranslator::translate_lifted(loki::formalism::FunctionExpressionView element, Builder& builder, Repository& context)
{
    return std::visit(
        [&]<typename T>(const T& arg) -> FunctionExpression<LiftedTag>
        {
            if constexpr (std::is_same_v<T, loki::formalism::FunctionTermView>)
            {
                const auto fterm_view_variant = translate_lifted(arg, builder, context);
                return std::visit(Overloaded { [](FunctionTermView<LiftedTag, TotalCostTag>) -> FunctionExpression<LiftedTag>
                                               { throw std::runtime_error("Cannot create a lifted expression over total-cost."); },
                                               [](FunctionTermView<LiftedTag, TotalTimeTag>) -> FunctionExpression<LiftedTag>
                                               { throw std::runtime_error("Cannot create a lifted expression over total-time."); },
                                               []<FactKind F>(FunctionTermView<LiftedTag, F> fterm) { return FunctionExpression<LiftedTag>(fterm.index()); } },
                                  fterm_view_variant);
            }
            else
            {
                return translate_lifted(arg, builder, context);
            }
        },
        element);
}

FunctionTermViewVariant LokiToTyrTranslator::translate_lifted(loki::formalism::FunctionTermView element, Builder& builder, Repository& context)
{
    auto function_view_variant = translate_common(element.function(), builder, context);

    return std::visit(
        [&]<FactKind Tag>(FunctionView<Tag> function) -> FunctionTermViewVariant
        {
            auto parameters = checkout<Parameters>(builder);
            parameters->variables = m_param_map.variables;
            auto fterm = checkout<FunctionTerm<LiftedTag, Tag>>(builder);
            fterm->parameters = context.insert(*parameters, builder).first;
            fterm->function = function;
            this->translate_lifted(element.terms(), builder, context, fterm->terms);
            return context.insert(*fterm, builder).first;
        },
        function_view_variant);
}

urd::index<BinaryOperator<LiftedTag, ::tyr::formalism::BooleanOperatorKind>>
LokiToTyrTranslator::translate_lifted(loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>> element,
                                      Builder& builder,
                                      Repository& context)
{
    auto build_binary_op = [&](BooleanOperatorKind operation) -> urd::index<BinaryOperator<LiftedTag, ::tyr::formalism::BooleanOperatorKind>>
    {
        auto binary = checkout<BinaryOperator<LiftedTag, BooleanOperatorKind>>(builder);
        binary->operation = operation;
        binary->left_operand = translate_lifted(element.left(), builder, context);
        binary->right_operand = translate_lifted(element.right(), builder, context);
        return urd::index<BinaryOperator<LiftedTag, ::tyr::formalism::BooleanOperatorKind>>(context.insert(*binary, builder).first.index());
    };

    return build_binary_op(comparator_of(element.comparator()));
}

urd::index<ConjunctiveCondition<LiftedTag>> LokiToTyrTranslator::translate_lifted(loki::formalism::ConditionView element,
                                                                                  const urd::flat_vector<urd::index<Variable>>& parameters,
                                                                                  Builder& builder,
                                                                                  Repository& context)
{
    auto conj_condition = checkout<ConjunctiveCondition<LiftedTag>>(builder);

    conj_condition->variables = parameters;

    const auto insert_literal = [&](LiteralViewVariant literal_view_variant)
    {
        std::visit(Overloaded { [&](LiteralView<LiftedTag, StaticTag> literal) { conj_condition->static_literals.push_back(literal); },
                                [&](LiteralView<LiftedTag, FluentTag> literal) { conj_condition->fluent_literals.push_back(literal); },
                                [&](LiteralView<LiftedTag, DerivedTag> literal) { conj_condition->derived_literals.push_back(literal); } },
                   literal_view_variant);
    };

    // The literals and numeric constraints of a conjunction (nested ones too); of a durative action's timed parts, those
    // at the time point being translated.
    std::function<void(loki::formalism::ConditionView)> add = [&](loki::formalism::ConditionView condition)
    {
        std::visit(
            [&]<typename ConditionT>(const ConditionT& part)
            {
                if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::AndTag>>>)
                {
                    for (const auto& nested : part.conditions())
                        add(nested);
                }
                else if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::LiteralTag>>>)
                {
                    insert_literal(translate_lifted(part.literal(), builder, context));
                }
                else if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>>>)
                {
                    conj_condition->numeric_constraints.emplace_back() = translate_lifted(part, builder, context);
                }
                else if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::TimedTag>>>)
                {
                    if (!m_time)
                        throw std::invalid_argument("A timed condition outside a durative action.");
                    if (part.time() == *m_time)
                        add(part.condition());
                }
                else if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::PreferenceTag>>>
                                   || std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::ForallTag>>>)
                {
                    // A preference (a universal one under its forall) is soft: translate_preferences.
                }
                else
                {
                    throw std::logic_error("Unexpected condition.");
                }
            },
            condition);
    };
    add(element);
    for (const auto constraint : m_duration_constraints)
        conj_condition->numeric_constraints.emplace_back() = translate_lifted(constraint, builder, context);

    return context.insert(*conj_condition, builder).first.index();
}

NumericEffectViewVariant LokiToTyrTranslator::translate_lifted(loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::NumericTag>> element,
                                                               Builder& builder,
                                                               Repository& context)
{
    auto fterm_view_variant = translate_lifted(element.function(), builder, context);

    auto build = [&]<FactKind F>(FunctionTermView<LiftedTag, F> fterm, NumericEffectOperatorKind operation) -> NumericEffectViewVariant
    {
        auto numeric_effect = checkout<NumericEffect<LiftedTag, F>>(builder);

        numeric_effect->operation = operation;
        numeric_effect->fterm = fterm;
        numeric_effect->fexpr = this->translate_lifted(element.expression(), builder, context);
        return context.insert(*numeric_effect, builder).first;
    };

    const auto operation = [&]
    {
        switch (element.operation())
        {
            case loki::formalism::NumericEffectOperator::Assign:
                return NumericEffectOperatorKind::Assign;
            case loki::formalism::NumericEffectOperator::Increase:
                return NumericEffectOperatorKind::Increase;
            case loki::formalism::NumericEffectOperator::Decrease:
                return NumericEffectOperatorKind::Decrease;
            case loki::formalism::NumericEffectOperator::ScaleUp:
                return NumericEffectOperatorKind::ScaleUp;
            case loki::formalism::NumericEffectOperator::ScaleDown:
                return NumericEffectOperatorKind::ScaleDown;
            default:
                throw std::runtime_error("Unexpected case.");
        }
    };

    return std::visit(Overloaded { [](FunctionTermView<LiftedTag, StaticTag>) -> NumericEffectViewVariant
                                   { throw std::logic_error("A numeric effect on a static function term: a function term an effect changes is fluent."); },
                                   [&](FunctionTermView<LiftedTag, FluentTag> fterm) { return build(fterm, operation()); },
                                   [&](FunctionTermView<LiftedTag, TotalCostTag> fterm)
                                   {
                                       if (element.operation() != loki::formalism::NumericEffectOperator::Increase)
                                           throw std::runtime_error("A numeric effect on total-cost must increase it.");
                                       return build(fterm, NumericEffectOperatorKind::Increase);
                                   },
                                   [](FunctionTermView<LiftedTag, TotalTimeTag>) -> NumericEffectViewVariant
                                   { throw std::invalid_argument("A numeric effect on total-time: it is the plan's duration, which no effect changes."); } },
                      fterm_view_variant);
}

namespace
{
/// The kinds of choice of nature an effect holds, nested ones too: whether it has a oneof, a probabilistic effect.
struct ChoiceKinds
{
    bool oneof = false;
    bool probabilistic = false;
};

void collect_choice_kinds(loki::formalism::EffectView effect, ChoiceKinds& kinds)
{
    namespace lf = loki::formalism;
    std::visit(
        [&]<typename Part>(const Part& part)
        {
            if constexpr (std::same_as<Part, lf::EntityView<lf::Effect<lf::AndTag>>> || std::same_as<Part, lf::EntityView<lf::Effect<lf::OneOfTag>>>)
            {
                kinds.oneof = kinds.oneof || std::same_as<Part, lf::EntityView<lf::Effect<lf::OneOfTag>>>;
                for (const auto nested : part.effects())
                    collect_choice_kinds(nested, kinds);
            }
            else if constexpr (std::same_as<Part, lf::EntityView<lf::Effect<lf::ProbabilisticTag>>>)
            {
                kinds.probabilistic = true;
                for (const auto alternative : part.alternatives())
                    collect_choice_kinds(alternative.effect(), kinds);
            }
            else if constexpr (std::same_as<Part, lf::EntityView<lf::Effect<lf::ForallTag>>> || std::same_as<Part, lf::EntityView<lf::Effect<lf::WhenTag>>>
                               || std::same_as<Part, lf::EntityView<lf::Effect<lf::TimedTag>>>)
                collect_choice_kinds(part.effect(), kinds);
        },
        effect);
}

/// Calls f with the tag of the environment an action whose effect is `effect` (none: no effect) needs: deterministic
/// without choices of nature, nondeterministic with oneofs only, probabilistic with probabilistic effects only, general
/// with both.
template<typename F>
decltype(auto) with_environment_of(std::optional<loki::formalism::EffectView> effect, F&& f)
{
    auto kinds = ChoiceKinds {};
    if (effect.has_value())
        collect_choice_kinds(*effect, kinds);
    if (kinds.oneof && kinds.probabilistic)
        return f(GeneralTag {});
    else if (kinds.oneof)
        return f(NondeterministicTag {});
    else if (kinds.probabilistic)
        return f(ProbabilisticTag {});
    else
        return f(DeterministicTag {});
}
}

template<EnvironmentTag E>
void LokiToTyrTranslator::translate_lifted(loki::formalism::EffectView element,
                                           const urd::flat_vector<urd::index<Variable>>& parameters,
                                           Builder& builder,
                                           Repository& context,
                                           urd::flat_vector<urd::index<ConditionalEffect<LiftedTag>>>& output,
                                           const ChoiceScope<E>& scope)
{
    using ConditionalEffectData = urd::Store<urd::map<urd::index<ConjunctiveCondition<LiftedTag>>,
                                                      std::tuple<urd::flat_vector<urd::index<Variable>>,
                                                                 urd::flat_vector<urd::index<Literal<LiftedTag, FluentTag>>>,
                                                                 urd::flat_vector<urd::index<NumericEffect<LiftedTag, FluentTag>>>,
                                                                 urd::flat_optional<urd::index<NumericEffect<LiftedTag, TotalCostTag>>>>>,
                                             urd::sorted>;

    /// The conjunction of `parts` over `variables` (each part over a prefix of them).
    const auto conjunction = [&](const std::vector<urd::index<ConjunctiveCondition<LiftedTag>>>& parts, const urd::flat_vector<urd::index<Variable>>& variables)
    {
        auto condition = checkout<ConjunctiveCondition<LiftedTag>>(builder);
        for (const auto variable : variables)
            condition->variables.emplace_back(variable);
        for (const auto part_index : parts)
        {
            const auto part = context.view(part_index);
            for (const auto literal : part.template literals<StaticTag>())
                condition->static_literals.emplace_back(literal.index());
            for (const auto literal : part.template literals<FluentTag>())
                condition->fluent_literals.emplace_back(literal.index());
            for (const auto literal : part.template literals<DerivedTag>())
                condition->derived_literals.emplace_back(literal.index());
            for (const auto constraint : part.numeric_constraints())
                condition->numeric_constraints.emplace_back(constraint.index());
        }
        return context.insert(*condition, builder).first.index();
    };

    /// Translates a choice of nature (its alternatives' effects, their probabilities if given) under the forall variables
    /// and when condition in scope. Each alternative is translated as an effect nested in the choice (its choices too,
    /// recursively: loki's normal form flattens only nests of one kind), then its effects are scoped into the choice: an
    /// effect's variables are those of the choices it is nested in and its own (the action's are bound already), its
    /// condition theirs and its own, so that each is a flat conditional effect of the action on its own.
    /// Shape: the choice's record (OneOfEffect<LiftedTag, Env>, or ProbabilisticEffect<LiftedTag, Env> with its
    /// probabilities); Env: the action's environment E (a parameter of its own, so that nothing of it is made for an
    /// environment without choices); `out`: the choices of the scope.
    const auto translate_choice = [&]<typename Shape, bool Probabilistic, NatureEnvironment Env>(const auto& alternatives,
                                                                                               const urd::flat_vector<urd::index<Variable>>& choice_variables,
                                                                                               urd::index<ConjunctiveCondition<LiftedTag>> choice_condition,
                                                                                               const urd::flat_vector<ygg::float_t>& probabilities,
                                                                                               auto& out)
    {
        auto variables = parameters;
        variables.insert(variables.end(), choice_variables.begin(), choice_variables.end());
        auto conditions = scope.conditions;
        conditions.push_back(choice_condition);

        auto outcomes = urd::flat_vector<urd::index<Outcome<LiftedTag, Env>>>();
        for (const auto alternative : alternatives)
        {
            auto effects = urd::flat_vector<urd::index<ConditionalEffect<LiftedTag>>>();
            auto nested_choices = typename choice_list_of<Env>::type();
            translate_lifted(alternative, variables, builder, context, effects, ChoiceScope<Env> { scope.action_arity, conditions, &nested_choices });

            auto outcome = checkout<Outcome<LiftedTag, Env>>(builder);
            for (const auto effect_index : effects)
            {
                const auto effect = context.view(effect_index);

                auto effect_variables = variables;
                for (const auto variable : effect.variables())
                    effect_variables.push_back(variable.index());
                auto parts = conditions;
                parts.push_back(effect.condition().index());

                auto scoped = checkout<ConditionalEffect<LiftedTag>>(builder);
                for (std::size_t i = scope.action_arity; i < effect_variables.size(); ++i)
                    scoped->variables.emplace_back(effect_variables[i]);
                scoped->condition = conjunction(parts, effect_variables);
                scoped->effect = effect.effect().index();
                outcome->effects.emplace_back(context.insert(*scoped, builder).first.index());
            }
            for (const auto nested_choice : nested_choices)
                outcome->choices.push_back(nested_choice);
            outcomes.push_back(context.insert(*outcome, builder).first.index());
        }

        auto choice = checkout<Shape>(builder);
        for (std::size_t i = scope.action_arity; i < variables.size(); ++i)
            choice->variables.emplace_back(variables[i]);
        choice->condition = conjunction(conditions, variables);
        for (const auto outcome : outcomes)
            choice->outcomes.emplace_back(outcome);
        if constexpr (Probabilistic)
            for (const auto probability : probabilities)
                choice->probabilities.push_back(probability);
        out.push_back(Choice<LiftedTag, Env>(context.insert(*choice, builder).first.index()));
    };

    // The effects of the timed effects: each of its start, over-all and end parts.
    using EffectParts = ConditionalEffectData::mapped_type;

    struct TimedEffectData
    {
        urd::index<ConjunctiveCondition<LiftedTag>> start;
        urd::index<ConjunctiveCondition<LiftedTag>> over_all;
        urd::index<ConjunctiveCondition<LiftedTag>> end;
        EffectParts parts;
    };

    auto timed_effects_data = std::vector<TimedEffectData>();
    const auto timed_effect_data = [&](urd::index<ConjunctiveCondition<LiftedTag>> start,
                                       urd::index<ConjunctiveCondition<LiftedTag>> over_all,
                                       urd::index<ConjunctiveCondition<LiftedTag>> end) -> EffectParts&
    {
        const auto it = std::ranges::find_if(timed_effects_data,
                                             [&](const TimedEffectData& data) { return data.start == start && data.over_all == over_all && data.end == end; });
        if (it != timed_effects_data.end())
            return it->parts;
        return timed_effects_data.emplace_back(TimedEffectData { start, over_all, end, EffectParts {} }).parts;
    };

    const auto translate_effect_func = [&](loki::formalism::EffectView effect, ConditionalEffectData& ref_conditional_effect_data)
    {
        auto tmp_effect = effect;

        auto universal_parameters = urd::flat_vector<urd::index<Variable>> {};

        /* 1. Parse universal part. */

        std::visit(
            [&]<typename SubEffectT>(const SubEffectT& subeffect)
            {
                if constexpr (std::is_same_v<SubEffectT, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::ForallTag>>>)
                {
                    translate_common(subeffect.parameters(), builder, context, universal_parameters);

                    tmp_effect = subeffect.effect();
                }
            },
            tmp_effect);

        // Of a durative action, the part under a forall is timed itself, or a when whose effect is: only the parts at the
        // time point being translated. A when whose effect is at the end and whose condition is timed earlier too (at the
        // start, over all) is a timed effect: its end part its condition, its earlier parts beside it (m_timed_effects).
        using TimedEffect = loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::TimedTag>>;
        using WhenEffect = loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::WhenTag>>;
        auto timed_when = false;
        if (const auto* timed = std::get_if<TimedEffect>(&tmp_effect))
        {
            if (!m_time)
                throw std::invalid_argument("A timed effect outside a durative action.");
            if (timed->time() != *m_time)
                return;
            tmp_effect = timed->effect();
        }
        if (const auto* when = std::get_if<WhenEffect>(&tmp_effect))
        {
            // Its effect's time: its own where it is timed, the enclosing one's otherwise.
            const auto when_effect = when->effect();
            if (const auto* timed = std::get_if<TimedEffect>(&when_effect))
            {
                if (!m_time)
                    throw std::invalid_argument("A timed effect outside a durative action.");
                if (timed->time() != *m_time)
                    return;
            }
            if (m_time && !timed_only_at(when->condition(), *m_time))
            {
                if (*m_time != loki::formalism::TimeSpecifier::End || m_timed_effects == nullptr)
                    throw std::invalid_argument("A conditional effect whose condition is timed after its effect (an effect at the start, a condition "
                                                "over all or at the end).");
                timed_when = true;
            }
        }

        ///---------- Push parameters and parse scope -------------
        m_param_map.push_parameters(universal_parameters);
        {
            auto timed_start_condition = urd::index<ConjunctiveCondition<LiftedTag>>();
            auto timed_over_all_condition = urd::index<ConjunctiveCondition<LiftedTag>>();
            /* 2. Parse conditional part */
            auto conjunctive_condition = std::visit(
                [&]<typename SubEffectT>(const SubEffectT& subeffect)
                {
                    auto all_parameters = parameters;
                    all_parameters.insert(all_parameters.end(), universal_parameters.begin(), universal_parameters.end());

                    if constexpr (std::is_same_v<SubEffectT, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::WhenTag>>>)
                    {
                        auto when_condition = translate_lifted(subeffect.condition(), all_parameters, builder, context);
                        if (timed_when)
                        {
                            // Its parts at the start and over all, translated at those time points.
                            const auto effect_time = *m_time;
                            m_time = loki::formalism::TimeSpecifier::Start;
                            timed_start_condition = translate_lifted(subeffect.condition(), all_parameters, builder, context);
                            m_time = loki::formalism::TimeSpecifier::OverAll;
                            timed_over_all_condition = translate_lifted(subeffect.condition(), all_parameters, builder, context);
                            m_time = effect_time;
                        }

                        tmp_effect = subeffect.effect();

                        return when_condition;
                    }
                    else
                    {
                        // Create empty conjunctive condition for unconditional effects
                        auto conj_cond = checkout<ConjunctiveCondition<LiftedTag>>(builder);
                        return context.insert(*conj_cond, builder).first.index();
                    }
                },
                tmp_effect);

            // Fetch container to store the deterministic effects of this condition (a choice has its own; a timed effect's
            // are those of its three parts).
            const auto effect_data = [&]() -> auto&
            {
                auto& data = timed_when ? timed_effect_data(timed_start_condition, timed_over_all_condition, conjunctive_condition) :
                                          ref_conditional_effect_data[conjunctive_condition];
                auto& stored_universal = std::get<0>(data);
                if (stored_universal.empty())
                    stored_universal = universal_parameters;
                else
                    assert(stored_universal.size() == universal_parameters.size() && "Same guard but different forall-scope.");
                return data;
            };

            /* 3. Parse effect part */
            if (const auto* timed = std::get_if<TimedEffect>(&tmp_effect))
                tmp_effect = timed->effect();
            std::visit(
                [&]<typename SubEffectT>(const SubEffectT& subeffect)
                {
                    if constexpr (std::is_same_v<SubEffectT, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::OneOfTag>>>
                                  || std::is_same_v<SubEffectT, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::ProbabilisticTag>>>)
                    {
                        if (timed_when)
                            throw std::invalid_argument("A oneof or probabilistic effect under a conditional effect whose condition is timed before its end.");
                    }
                    if constexpr (std::is_same_v<SubEffectT, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::OneOfTag>>>)
                    {
                        if constexpr (OneOfEnvironment<E>)
                            translate_choice.template operator()<OneOfEffect<LiftedTag, E>, false, E>(subeffect.effects(),
                                                                                                       universal_parameters,
                                                                                                       conjunctive_condition,
                                                                                                       urd::flat_vector<ygg::float_t>(),
                                                                                                       *scope.choices);
                        else
                            throw std::logic_error("A oneof in an action whose environment has none (with_environment_of).");
                    }
                    else if constexpr (std::is_same_v<SubEffectT, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::ProbabilisticTag>>>)
                    {
                        auto alternatives = std::vector<loki::formalism::EffectView>();
                        auto probabilities = urd::flat_vector<ygg::float_t>();
                        for (const auto alternative : subeffect.alternatives())
                        {
                            alternatives.push_back(alternative.effect());
                            probabilities.push_back(alternative.probability());
                        }
                        if constexpr (ChanceEnvironment<E>)
                            translate_choice.template operator()<ProbabilisticEffect<LiftedTag, E>, true, E>(alternatives,
                                                                                                              universal_parameters,
                                                                                                              conjunctive_condition,
                                                                                                              probabilities,
                                                                                                              *scope.choices);
                        else
                            throw std::logic_error("A probabilistic effect in an action whose environment has none (with_environment_of).");
                    }
                    else if constexpr (std::is_same_v<SubEffectT, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::LiteralTag>>>)
                    {
                        auto& data_fluent_literals = std::get<1>(effect_data());
                        const auto literal_view_variant = translate_lifted(subeffect.literal(), builder, context);

                        std::visit(Overloaded { [](LiteralView<LiftedTag, StaticTag>) { throw std::logic_error("Effect literal cannot be Static!"); },
                                                [&](LiteralView<LiftedTag, FluentTag> literal) { data_fluent_literals.push_back(literal.index()); },
                                                [](LiteralView<LiftedTag, DerivedTag>) { throw std::runtime_error("Effect literal cannot be Derived!"); } },
                                   literal_view_variant);
                    }
                    else if constexpr (std::is_same_v<SubEffectT, loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::NumericTag>>>)
                    {
                        auto& data_fluent_numeric_effects = std::get<2>(effect_data());
                        auto& data_total_cost_effect = std::get<3>(effect_data());
                        const auto numeric_effect_view_variant = translate_lifted(subeffect, builder, context);

                        std::visit(Overloaded { [&](NumericEffectView<LiftedTag, FluentTag> numeric_effect)
                                                { data_fluent_numeric_effects.push_back(numeric_effect.index()); },
                                                [&](NumericEffectView<LiftedTag, TotalCostTag> numeric_effect)
                                                {
                                                    assert(!data_total_cost_effect);
                                                    data_total_cost_effect = numeric_effect.index();
                                                } },
                                   numeric_effect_view_variant);
                    }
                    else
                    {
                        throw std::runtime_error("Unexpected effect");
                    }
                },
                tmp_effect);
        }
        ///---------- Pop parameters -------------
        m_param_map.pop_parameters(universal_parameters);
    };

    /* Parse the effect: its conjuncts (nested ones too); of a durative action's timed parts, those at the time point being
       translated. */
    auto conditional_effect_data = ConditionalEffectData {};
    std::function<void(loki::formalism::EffectView)> translate_part = [&](loki::formalism::EffectView effect)
    {
        if (const auto* and_effect = std::get_if<loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::AndTag>>>(&effect))
        {
            for (const auto& nested_effect : and_effect->effects())
                translate_part(nested_effect);
        }
        else if (const auto* timed = std::get_if<loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::TimedTag>>>(&effect))
        {
            if (!m_time)
                throw std::invalid_argument("A timed effect outside a durative action.");
            if (timed->time() == *m_time)
                translate_part(timed->effect());
        }
        else
        {
            translate_effect_func(effect, conditional_effect_data);
        }
    };
    translate_part(element);

    /* Instantiate conditional effects (a timed one's into m_timed_effects, with its earlier parts). */
    const auto instantiate = [&](urd::index<ConjunctiveCondition<LiftedTag>> cond_conjunctive_condition, const EffectParts& value)
    {
        const auto& [cond_effect_universal_parameters, cond_effect_fluent_literals, cond_effect_fluent_numeric_effects, cond_effect_total_cost_effects] =
            value;

        auto conj_effect = checkout<ConjunctiveEffect<LiftedTag>>(builder);
        for (const auto& literal : cond_effect_fluent_literals)
            conj_effect->literals.emplace_back() = literal;
        for (const auto& numeric_effect : cond_effect_fluent_numeric_effects)
            conj_effect->numeric_effects.emplace_back() = numeric_effect;
        conj_effect->total_cost_effect = cond_effect_total_cost_effects;
        const auto conj_effect_index = context.insert(*conj_effect, builder).first.index();

        auto cond_effect = checkout<ConditionalEffect<LiftedTag>>(builder);
        for (const auto& variable : cond_effect_universal_parameters)
            cond_effect->variables.emplace_back() = variable;
        cond_effect->condition = cond_conjunctive_condition;
        cond_effect->effect = conj_effect_index;
        return context.insert(*cond_effect, builder).first.index();
    };
    for (const auto& [cond_conjunctive_condition, value] : conditional_effect_data)
        output.emplace_back() = instantiate(cond_conjunctive_condition, value);
    for (const auto& data : timed_effects_data)
    {
        m_timed_effects->effects.push_back(instantiate(data.end, data.parts));
        m_timed_effects->start_conditions.push_back(data.start);
        m_timed_effects->over_all_conditions.push_back(data.over_all);
    }
}

urd::index<ActionVariant<LiftedTag>> LokiToTyrTranslator::translate_lifted(loki::formalism::ActionView element, Builder& builder, Repository& context)
{
    return with_environment_of(element.effect(),
                               [&]<EnvironmentTag E>(E /*environment*/)
                               {
                                   const auto action = translate_action<E>(element, builder, context);
                                   auto variant = checkout<ActionVariant<LiftedTag>>(builder);
                                   variant->variant = action;
                                   return context.insert(*variant, builder).first.index();
                               });
}

template<EnvironmentTag E>
urd::index<Action<LiftedTag, E>> LokiToTyrTranslator::translate_action(loki::formalism::ActionView element, Builder& builder, Repository& context)
{
    auto action = checkout<Action<LiftedTag, E>>(builder);
    action->original_arity = element.original_arity();
    action->name = std::string(element.name());
    action->original_name = std::string(element.original_name());

    // 1. Translate conditions (the parameters: a list of indices the scope map reads, written into the builder)
    auto variables = urd::flat_vector<urd::index<Variable>>();
    translate_common(element.parameters(), builder, context, variables);
    action->variables = variables;

    ///---------- Push parameters and parse scope -------------
    m_param_map.push_parameters(variables);
    {
        auto conjunctive_condition = urd::index<ConjunctiveCondition<LiftedTag>>();
        if (element.precondition().has_value())
        {
            conjunctive_condition = translate_lifted(element.precondition().value(), variables, builder, context);
        }
        else
        {
            // Create empty one
            auto conj_cond = checkout<ConjunctiveCondition<LiftedTag>>(builder);
            conjunctive_condition = context.insert(*conj_cond, builder).first.index();
        }
        action->condition = conjunctive_condition;
        if (element.precondition().has_value())
        {
            auto preferences = std::vector<Constraint<LiftedTag>>();
            translate_preferences(element.precondition().value(), false, builder, context, preferences);
            for (const auto& preference : preferences)
                action->preferences.emplace_back() = preference;
        }

        // 2. Translate effects
        if (element.effect().has_value())
        {
            auto effects = urd::flat_vector<urd::index<ConditionalEffect<LiftedTag>>>();
            auto choices = typename choice_list_of<E>::type();
            translate_lifted(element.effect().value(), variables, builder, context, effects, ChoiceScope<E> { variables.size(), {}, &choices });
            action->effects = effects;
            if constexpr (NatureEnvironment<E>)
                action->choices = choices;
        }
    }
    ///---------- Pop parameters -------------
    m_param_map.pop_parameters(variables);

    return context.insert(*action, builder).first.index();
}

urd::index<ActionVariant<LiftedTag>>
LokiToTyrTranslator::translate_lifted(loki::formalism::DurativeActionView element, Builder& builder, Repository& context)
{
    return with_environment_of(element.effect(),
                               [&]<EnvironmentTag E>(E /*environment*/)
                               {
                                   const auto durative_action = translate_durative_action<E>(element, builder, context);
                                   auto variant = checkout<ActionVariant<LiftedTag>>(builder);
                                   variant->variant = durative_action;
                                   return context.insert(*variant, builder).first.index();
                               });
}

template<EnvironmentTag E>
urd::index<DurativeAction<LiftedTag, E>>
LokiToTyrTranslator::translate_durative_action(loki::formalism::DurativeActionView element, Builder& builder, Repository& context)
{
    auto action = checkout<Action<LiftedTag, E>>(builder);
    action->original_arity = element.original_arity();
    action->name = std::string(element.name());
    action->original_name = std::string(element.original_name());

    auto variables = urd::flat_vector<urd::index<Variable>>();
    translate_common(element.parameters(), builder, context, variables);
    action->variables = variables;

    // The duration constraints over ?duration that are no bounds, at its start and at its end.
    using NumericConstraint = loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>>;
    auto start_duration_constraints = std::vector<NumericConstraint>();
    auto end_duration_constraints = std::vector<NumericConstraint>();
    for_each_duration_bound(
        element,
        [](bool, ComparatorBounds, loki::formalism::FunctionExpressionView) {},
        [&](bool at_end, NumericConstraint constraint) { (at_end ? end_duration_constraints : start_duration_constraints).push_back(constraint); });

    // The condition at `time` (empty without one), with the duration constraints at it.
    const auto condition_at = [&](loki::formalism::TimeSpecifier time)
    {
        m_time = time;
        m_duration_constraints.clear();
        if (time == loki::formalism::TimeSpecifier::Start)
            m_duration_constraints = start_duration_constraints;
        else if (time == loki::formalism::TimeSpecifier::End)
            m_duration_constraints = end_duration_constraints;
        auto result = urd::index<ConjunctiveCondition<LiftedTag>>();
        if (element.condition().has_value())
        {
            result = translate_lifted(element.condition().value(), variables, builder, context);
        }
        else
        {
            auto empty = checkout<ConjunctiveCondition<LiftedTag>>(builder);
            if (!m_duration_constraints.empty())
                empty->variables = variables;
            for (const auto constraint : m_duration_constraints)
                empty->numeric_constraints.emplace_back() = translate_lifted(constraint, builder, context);
            result = context.insert(*empty, builder).first.index();
        }
        m_duration_constraints.clear();
        m_time.reset();
        return result;
    };
    // The effects and choices at `time` (at the end, the timed effects too).
    auto timed_effects = TimedEffects();
    const auto effects_at = [&](loki::formalism::TimeSpecifier time, auto& effects, auto& choices)
    {
        m_time = time;
        m_timed_effects = time == loki::formalism::TimeSpecifier::End ? &timed_effects : nullptr;
        if (element.effect().has_value())
            translate_lifted(element.effect().value(), variables, builder, context, effects, ChoiceScope<E> { variables.size(), {}, &choices });
        m_timed_effects = nullptr;
        m_time.reset();
    };

    ///---------- Push parameters and parse scope -------------
    m_param_map.push_parameters(variables);
    {
        // Its start: the action's own condition, effects and choices.
        action->condition = condition_at(loki::formalism::TimeSpecifier::Start);
        // Its preferences: at start and over all counted at its start, at end at its end.
        if (element.condition().has_value())
        {
            const auto preferences_at = [&](loki::formalism::TimeSpecifier time, auto& out)
            {
                m_time = time;
                auto preferences = std::vector<Constraint<LiftedTag>>();
                translate_preferences(element.condition().value(), false, builder, context, preferences);
                m_time.reset();
                for (const auto& preference : preferences)
                    out.emplace_back() = preference;
            };
            preferences_at(loki::formalism::TimeSpecifier::Start, action->preferences);
            preferences_at(loki::formalism::TimeSpecifier::OverAll, action->preferences);
        }
        auto start_effects = urd::flat_vector<urd::index<ConditionalEffect<LiftedTag>>>();
        auto start_choices = typename choice_list_of<E>::type();
        effects_at(loki::formalism::TimeSpecifier::Start, start_effects, start_choices);
        action->effects = start_effects;
        if constexpr (NatureEnvironment<E>)
            action->choices = start_choices;

        // The durative action: its start (that action), its duration, over-all condition and end.
        auto temporal_part = checkout<DurativeAction<LiftedTag, E>>(builder);
        temporal_part->start = context.insert(*action, builder).first;
        if (element.condition().has_value())
        {
            m_time = loki::formalism::TimeSpecifier::End;
            auto preferences = std::vector<Constraint<LiftedTag>>();
            translate_preferences(element.condition().value(), false, builder, context, preferences);
            m_time.reset();
            for (const auto& preference : preferences)
                temporal_part->end_preferences.push_back(preference);
        }
        for_each_duration_bound(
            element,
            [&](bool at_end, ComparatorBounds bounds, loki::formalism::FunctionExpressionView bound)
            {
                const auto expression = translate_lifted(bound, builder, context);
                if (bounds.lower)
                {
                    auto& list = bounds.strict ? (at_end ? temporal_part->end_strict_min_durations : temporal_part->strict_min_durations) :
                                                 (at_end ? temporal_part->end_min_durations : temporal_part->min_durations);
                    list.emplace_back() = expression;
                }
                if (bounds.upper)
                {
                    auto& list = bounds.strict ? (at_end ? temporal_part->end_strict_max_durations : temporal_part->strict_max_durations) :
                                                 (at_end ? temporal_part->end_max_durations : temporal_part->max_durations);
                    list.emplace_back() = expression;
                }
            },
            [](bool, NumericConstraint) {});
        temporal_part->over_all = condition_at(loki::formalism::TimeSpecifier::OverAll);
        temporal_part->end_condition = condition_at(loki::formalism::TimeSpecifier::End);
        auto end_effects = urd::flat_vector<urd::index<ConditionalEffect<LiftedTag>>>();
        auto end_choices = typename choice_list_of<E>::type();
        effects_at(loki::formalism::TimeSpecifier::End, end_effects, end_choices);
        temporal_part->end_effects = end_effects;
        if constexpr (NatureEnvironment<E>)
            temporal_part->end_choices = end_choices;
        temporal_part->timed_effects = timed_effects.effects;
        temporal_part->timed_effect_start_conditions = timed_effects.start_conditions;
        temporal_part->timed_effect_over_all_conditions = timed_effects.over_all_conditions;
        ///---------- Pop parameters -------------
        m_param_map.pop_parameters(variables);
        return context.insert(*temporal_part, builder).first.index();
    }
}

urd::index<Axiom<LiftedTag>> LokiToTyrTranslator::translate_lifted(loki::formalism::AxiomView element, Builder& builder, Repository& context)
{
    auto axiom = checkout<Axiom<LiftedTag>>(builder);

    auto variables = urd::flat_vector<urd::index<Variable>>();  // the scope map reads them
    translate_common(element.parameters(), builder, context, variables);
    axiom->variables = variables;

    ///---------- Push parameters and parse scope -------------
    m_param_map.push_parameters(variables);
    {
        axiom->body = translate_lifted(element.condition(), variables, builder, context);
        const auto literal_view_variant = translate_lifted(element.head(), builder, context);

        std::visit(Overloaded { [&](LiteralView<LiftedTag, DerivedTag> literal) { axiom->head = literal.atom(); },
                                [](auto) { throw std::runtime_error("ToMimirStructures::translate_lifted: Expected Literal<DerivedTag> in axiom head."); } },
                   literal_view_variant);
    }
    ///---------- Pop parameters -------------
    m_param_map.pop_parameters(variables);

    return context.insert(*axiom, builder).first.index();
}

/**
 * Grounded translation.
 */

urd::index<Object> LokiToTyrTranslator::translate_grounded(loki::formalism::TermView element, Builder& builder, Repository& context)
{
    return std::visit(Overloaded { [&](loki::formalism::ObjectView object) { return translate_common(object, builder, context); },
                                   [](loki::formalism::VariableView) -> urd::index<Object> { throw std::runtime_error("Expected ground term."); } },
                      element);
}

GroundAtomViewVariant LokiToTyrTranslator::translate_grounded(loki::formalism::AtomView element, Builder& builder, Repository& context)
{
    auto predicate_view_variant = translate_common(element.predicate(), builder, context);

    return std::visit(
        [&]<FactKind Tag>(PredicateView<Tag> predicate) -> GroundAtomViewVariant
        {
            auto atom = checkout<Atom<GroundTag, Tag>>(builder);
            atom->row =
                to_binding(predicate, element.terms(), builder, context, [&](const auto term) { return this->translate_grounded(term, builder, context); })
                    .first.index();
            return context.insert(*atom, builder).first;
        },
        predicate_view_variant);
}

GroundAtomOrFactViewVariant
LokiToTyrTranslator::translate_grounded(loki::formalism::AtomView element, Builder& builder, Repository& context, FDRContext& fdr_context)
{
    auto atom_variant = translate_grounded(element, builder, context);

    return std::visit(Overloaded { [&](AtomView<GroundTag, FluentTag> atom) -> GroundAtomOrFactViewVariant { return fdr_context.fact(atom); },
                                   []<FactKind F>(AtomView<GroundTag, F> atom) -> GroundAtomOrFactViewVariant { return atom; } },
                      atom_variant);
}

GroundLiteralViewVariant LokiToTyrTranslator::translate_grounded(loki::formalism::LiteralView element, Builder& builder, Repository& context)
{
    auto atom_view_variant = translate_grounded(element.atom(), builder, context);

    return std::visit(
        [&]<FactKind Tag>(AtomView<GroundTag, Tag> atom) -> GroundLiteralViewVariant
        {
            auto literal = checkout<Literal<GroundTag, Tag>>(builder);
            literal->atom = atom;
            literal->polarity = element.polarity();
            return context.insert(*literal, builder).first;
        },
        atom_view_variant);
}

GroundLiteralOrFactViewVariant
LokiToTyrTranslator::translate_grounded(loki::formalism::LiteralView element, Builder& builder, Repository& context, FDRContext& fdr_context)
{
    auto literal_view_variant = translate_grounded(element, builder, context);

    return std::visit(Overloaded { [&](LiteralView<GroundTag, FluentTag> literal) -> GroundLiteralOrFactViewVariant
                                   { return std::make_pair(fdr_context.fact(literal.atom()), literal.polarity()); },
                                   []<FactKind F>(LiteralView<GroundTag, F> literal) -> GroundLiteralOrFactViewVariant { return literal; } },
                      literal_view_variant);
}

FunctionExpression<GroundTag>
LokiToTyrTranslator::translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::NumberTag>> element,
                                        Builder&,
                                        Repository&)
{ return FunctionExpression<GroundTag>(static_cast<ygg::float_t>(element.value())); }

FunctionExpression<GroundTag>
LokiToTyrTranslator::translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::BinaryTag>> element,
                                        Builder& builder,
                                        Repository& context)
{
    auto build_binary_op = [&](ArithmeticOperatorKind operation) -> FunctionExpression<GroundTag>
    {
        auto binary = checkout<BinaryOperator<GroundTag, ArithmeticOperatorKind>>(builder);
        binary->operation = operation;
        binary->left_operand = translate_grounded(element.left(), builder, context);
        binary->right_operand = translate_grounded(element.right(), builder, context);
        return FunctionExpression<GroundTag>(context.insert(*binary, builder).first.index());
    };

    switch (element.operation())
    {
        case loki::formalism::BinaryArithmeticOperator::Add:
            return build_binary_op(ArithmeticOperatorKind::Add);
        case loki::formalism::BinaryArithmeticOperator::Sub:
            return build_binary_op(ArithmeticOperatorKind::Sub);
        case loki::formalism::BinaryArithmeticOperator::Mul:
            return build_binary_op(ArithmeticOperatorKind::Mul);
        case loki::formalism::BinaryArithmeticOperator::Div:
            return build_binary_op(ArithmeticOperatorKind::Div);
        default:
            throw std::runtime_error("Unexpected case");
    }
}

FunctionExpression<GroundTag>
LokiToTyrTranslator::translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::MultiTag>> element,
                                        Builder& builder,
                                        Repository& context)
{
    auto build_multi_op = [&](ArithmeticOperatorKind operation) -> FunctionExpression<GroundTag>
    {
        auto multi = checkout<MultiOperator<GroundTag, ArithmeticOperatorKind>>(builder);
        multi->operation = operation;
        translate_grounded(element.args(), builder, context, multi->operands);
        return FunctionExpression<GroundTag>(context.insert(*multi, builder).first.index());
    };

    switch (element.operation())
    {
        case loki::formalism::MultiArithmeticOperator::Add:
            return build_multi_op(ArithmeticOperatorKind::Add);
        case loki::formalism::MultiArithmeticOperator::Mul:
            return build_multi_op(ArithmeticOperatorKind::Mul);
        default:
            throw std::runtime_error("Unexpected case");
    }
}

FunctionExpression<GroundTag>
LokiToTyrTranslator::translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::UnaryTag>> element,
                                        Builder& builder,
                                        Repository& context)
{
    auto minus = checkout<UnaryOperator<GroundTag, ArithmeticOperatorKind>>(builder);
    minus->operation = ArithmeticOperatorKind::Sub;
    minus->operand = translate_grounded(element.expression(), builder, context);
    return FunctionExpression<GroundTag>(context.insert(*minus, builder).first.index());
}

FunctionExpression<GroundTag> LokiToTyrTranslator::translate_grounded(loki::formalism::FunctionExpressionView element, Builder& builder, Repository& context)
{
    return std::visit(
        [&]<typename T>(const T& arg) -> FunctionExpression<GroundTag>
        {
            if constexpr (std::is_same_v<T, loki::formalism::FunctionTermView>)
            {
                const auto fterm_view_variant = translate_grounded(arg, builder, context);
                return std::visit([](auto&& fterm) -> FunctionExpression<GroundTag> { return FunctionExpression<GroundTag>(fterm.index()); },
                                  fterm_view_variant);
            }
            else
            {
                return translate_grounded(arg, builder, context);
            }
        },
        element);
}

GroundFunctionTermViewVariant LokiToTyrTranslator::translate_grounded(loki::formalism::FunctionTermView element, Builder& builder, Repository& context)
{
    auto function_view_variant = translate_common(element.function(), builder, context);

    return std::visit(
        [&]<FactKind Tag>(FunctionView<Tag> function) -> GroundFunctionTermViewVariant
        {
            auto fterm = checkout<FunctionTerm<GroundTag, Tag>>(builder);
            fterm->row =
                to_binding(function, element.terms(), builder, context, [&](const auto term) { return this->translate_grounded(term, builder, context); })
                    .first.index();
            return context.insert(*fterm, builder).first;
        },
        function_view_variant);
}

GroundFunctionTermValueViewVariant
LokiToTyrTranslator::translate_grounded(loki::formalism::InitialFunctionValueView element, Builder& builder, Repository& context)
{
    auto fterm_view_variant = translate_grounded(element.function(), builder, context);

    return std::visit(
        [&]<FactKind Tag>(FunctionTermView<GroundTag, Tag> fterm) -> GroundFunctionTermValueViewVariant
        {
            // total-time is the plan's duration: 0 where it starts, which no problem sets (PDDL 2.1).
            if constexpr (std::same_as<Tag, TotalTimeTag>)
                throw std::invalid_argument("An initial value of total-time: it is the plan's duration, 0 at its start, which a problem does not set.");
            else
            {
            auto fterm_value = checkout<FunctionTermValue<GroundTag, Tag>>(builder);
            fterm_value->fterm = fterm;
            fterm_value->value = std::visit(
                []<typename T>(const T& expression) -> ygg::float_t
                {
                    if constexpr (std::is_same_v<T, loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::NumberTag>>>)
                        return expression.value();
                    else
                        throw std::logic_error("Expected numeric initial function value: loki evaluates every initial value to a number.");
                },
                element.value());
            return context.insert(*fterm_value, builder).first;
            }
        },
        fterm_view_variant);
}

urd::index<BinaryOperator<GroundTag, ::tyr::formalism::BooleanOperatorKind>>
LokiToTyrTranslator::translate_grounded(loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>> element,
                                        Builder& builder,
                                        Repository& context)
{
    auto build_binary_op = [&](BooleanOperatorKind operation) -> urd::index<BinaryOperator<GroundTag, ::tyr::formalism::BooleanOperatorKind>>
    {
        auto binary = checkout<BinaryOperator<GroundTag, BooleanOperatorKind>>(builder);
        binary->operation = operation;
        binary->left_operand = translate_grounded(element.left(), builder, context);
        binary->right_operand = translate_grounded(element.right(), builder, context);
        return urd::index<BinaryOperator<GroundTag, ::tyr::formalism::BooleanOperatorKind>>(context.insert(*binary, builder).first.index());
    };

    return build_binary_op(comparator_of(element.comparator()));
}

urd::index<ConjunctiveCondition<GroundTag>>
LokiToTyrTranslator::translate_grounded(loki::formalism::ConditionView element, Builder& builder, Repository& context, FDRContext& fdr_context)
{
    auto conj_condition = checkout<ConjunctiveCondition<GroundTag>>(builder);

    const auto insert_literal = [&](GroundLiteralOrFactViewVariant literal_or_fact_view_variant)
    {
        std::visit(Overloaded { [&](LiteralView<GroundTag, StaticTag> literal) { conj_condition->static_literals.push_back(literal); },
                                [&](const std::pair<FDRFactView<FluentTag>, bool>& fact)
                                {
                                    (fact.second ? conj_condition->positive_facts : conj_condition->negative_facts).push_back(urd::make<FDRFact<FluentTag>>(fact.first.variable(), fact.first.value()));
                                },
                                [&](LiteralView<GroundTag, DerivedTag> literal) { conj_condition->derived_literals.push_back(literal); } },
                   literal_or_fact_view_variant);
    };

    return std::visit(
        [&]<typename ConditionT>(const ConditionT& condition) -> urd::index<ConjunctiveCondition<GroundTag>>
        {
            if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::AndTag>>>)
            {
                for (const auto& part : condition.conditions())
                {
                    std::visit(
                        [&]<typename SubConditionT>(const SubConditionT& subcondition)
                        {
                            if constexpr (std::is_same_v<SubConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::LiteralTag>>>)
                            {
                                const auto literal_or_fact_view_variant = translate_grounded(subcondition.literal(), builder, context, fdr_context);

                                insert_literal(literal_or_fact_view_variant);
                            }
                            else if constexpr (std::is_same_v<SubConditionT,
                                                              loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>>>)
                            {
                                const auto numeric_constraint = translate_grounded(subcondition, builder, context);

                                conj_condition->numeric_constraints.emplace_back() = numeric_constraint;
                            }
                            else if constexpr (std::is_same_v<SubConditionT,
                                                              loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::PreferenceTag>>>
                                               || std::is_same_v<SubConditionT,
                                                                 loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::ForallTag>>>)
                            {
                                // A goal preference is soft: the task's constraints hold it (translate_preferences).
                            }
                            else
                            {
                                throw std::logic_error("Unexpected condition.");
                            }
                        },
                        part);
                }

                return context.insert(*conj_condition, builder).first.index();
            }
            else if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::LiteralTag>>>)
            {
                const auto index_literal_variant = translate_grounded(condition.literal(), builder, context, fdr_context);

                insert_literal(index_literal_variant);

                return context.insert(*conj_condition, builder).first.index();
            }
            else if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>>>)
            {
                const auto numeric_constraint = translate_grounded(condition, builder, context);

                conj_condition->numeric_constraints.emplace_back() = numeric_constraint;

                return context.insert(*conj_condition, builder).first.index();
            }
            else if constexpr (std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::PreferenceTag>>>
                               || std::is_same_v<ConditionT, loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::ForallTag>>>)
            {
                return context.insert(*conj_condition, builder).first.index();
            }
            else
            {
                throw std::logic_error("Unexpected condition.");
            }
        },
        element);
}

urd::index<Metric> LokiToTyrTranslator::translate_grounded(loki::formalism::MetricView element, Builder& builder, Repository& context)
{
    auto metric = checkout<Metric>(builder);

    metric->fexpr = translate_grounded(element.expression(), builder, context);
    metric->optimization_direction = element.optimization_direction() == loki::formalism::OptimizationDirection::Minimize ? OptimizationDirection::Minimize :
                                                                                                                            OptimizationDirection::Maximize;

    return context.insert(*metric, builder).first.index();
}

PlanningDomain LokiToTyrTranslator::translate(const loki::formalism::DomainView& element, std::optional<std::filesystem::path> path)
{
    auto builder = Builder();
    auto context = std::make_shared<Repository>();

    /* Perform static type analysis */
    prepare(element);

    auto domain = checkout<Domain>(builder);

    /* Name */
    domain->name = element.name();

    /* Requirements section */
    translate_requirements(element.requirements(), domain->requirements);

    /* Constants section */
    translate_common(element.constants(), builder, *context, domain->constants);

    /* Predicates section */
    for (const auto predicate : element.predicates())
        std::visit(Overloaded { [&](PredicateView<StaticTag> p) { domain->static_predicates.push_back(p); },
                                [&](PredicateView<FluentTag> p) { domain->fluent_predicates.push_back(p); },
                                [&](PredicateView<DerivedTag> p) { domain->derived_predicates.push_back(p); } },
                   translate_common(predicate, builder, *context));

    /* Functions section */
    for (const auto function : element.functions())
        std::visit(Overloaded { [&](FunctionView<StaticTag> f) { domain->static_functions.push_back(f); },
                                [&](FunctionView<FluentTag> f) { domain->fluent_functions.push_back(f); },
                                [&](FunctionView<TotalCostTag> f) { domain->total_cost_function = f; },
                                [&](FunctionView<TotalTimeTag> f) { domain->total_time_function = f; } },
                   translate_common(function, builder, *context));

    /* Structures section */
    // Each action and durative action among the actions (its ActionVariant), and into the list of its kind and of the
    // environment its effects need.
    const auto add = [&]<typename R>(urd::index_view<R, Repository> record)
    {
        const auto index = record.index();
        if constexpr (std::same_as<R, Action<LiftedTag, DeterministicTag>>)
            domain->deterministic_actions.push_back(index);
        else if constexpr (std::same_as<R, Action<LiftedTag, NondeterministicTag>>)
            domain->nondeterministic_actions.push_back(index);
        else if constexpr (std::same_as<R, Action<LiftedTag, ProbabilisticTag>>)
            domain->probabilistic_actions.push_back(index);
        else if constexpr (std::same_as<R, Action<LiftedTag, GeneralTag>>)
            domain->general_actions.push_back(index);
        else if constexpr (std::same_as<R, DurativeAction<LiftedTag, DeterministicTag>>)
            domain->deterministic_durative_actions.push_back(index);
        else if constexpr (std::same_as<R, DurativeAction<LiftedTag, NondeterministicTag>>)
            domain->nondeterministic_durative_actions.push_back(index);
        else if constexpr (std::same_as<R, DurativeAction<LiftedTag, ProbabilisticTag>>)
            domain->probabilistic_durative_actions.push_back(index);
        else
            domain->general_durative_actions.push_back(index);
    };
    const auto add_variant = [&](urd::index<ActionVariant<LiftedTag>> variant)
    {
        domain->actions.push_back(variant);
        std::visit(add, urd::resolve(variant, *context).variant());
    };
    for (const auto action : element.actions())
        add_variant(translate_lifted(action, builder, *context));
    for (const auto durative_action : element.durative_actions())
        add_variant(translate_lifted(durative_action, builder, *context));
    translate_lifted(element.axioms(), builder, *context, domain->axioms);

    /* Constraints section (PDDL 3), and the derived predicates and axioms of its and its preferences' state formulas */
    if (const auto constraints = element.constraints())
    {
        auto translated = std::vector<Constraint<LiftedTag>>();
        translate_constraints(constraints.value(), builder, *context, translated);
        for (const auto& constraint : translated)
            domain->constraints.emplace_back() = constraint;
    }
    for (const auto predicate : m_generated_predicates)
        domain->derived_predicates.emplace_back() = predicate;
    for (const auto axiom : m_generated_axioms)
        domain->axioms.emplace_back() = axiom;
    m_generated_predicates.clear();
    m_generated_axioms.clear();

    return PlanningDomain(context->insert(*domain, builder).first, context, std::move(path));
}

PlanningTask<LiftedTag>
LokiToTyrTranslator::translate(const loki::formalism::TaskView& element, PlanningDomain domain, std::optional<std::filesystem::path> path)
{
    auto builder = Builder();

    /* Perform static type analysis */
    prepare(element);

    auto task = checkout<Task<LiftedTag>>(builder);

    auto task_context = std::make_shared<Repository>(domain.repository().get());

    auto fdr_context = std::make_shared<FDRContext>(task_context);

    /* Name */
    task->name = element.name();

    /* Domain */
    task->domain = domain.domain();

    auto task_derived_predicates = urd::Store<urd::set<std::string>, urd::stable_refs> {};
    for (const auto predicate : domain.domain().predicates<DerivedTag>())
        task_derived_predicates.insert(std::string(predicate.name()));

    auto insert_task_predicate = [&](const auto& predicate_view_variant)
    {
        std::visit(Overloaded { [&](PredicateView<DerivedTag> p)
                                {
                                    if (task_derived_predicates.insert(std::string(p.name())).second)
                                        task->derived_predicates.push_back(p);
                                },
                                [](auto) {} },
                   predicate_view_variant);
    };

    for (const auto predicate : element.domain().predicates())
        insert_task_predicate(translate_common(predicate, builder, *task_context));

    for (const auto predicate : element.predicates())
        insert_task_predicate(translate_common(predicate, builder, *task_context));

    /* Requirements section */
    translate_requirements(element.requirements(), task->requirements);

    /* Objects section */
    translate_common(element.objects(), builder, *task_context, task->objects);

    /* Initial section */
    for (const auto& literal : element.initial_literals())
        std::visit(Overloaded { [&](LiteralView<GroundTag, StaticTag> l) { task->static_atoms.push_back(l.atom()); },
                                [&](const std::pair<FDRFactView<FluentTag>, bool>& fact)
                                { task->fluent_atoms.push_back(fact.first.atom().value()); },  // we know it must have a value
                                [](LiteralView<GroundTag, DerivedTag>)
                                { throw std::runtime_error("Derived ground atoms are not allowed to be defined in the initial section."); } },
                   translate_grounded(literal, builder, *task_context, *fdr_context));

    for (const auto fterm_value : element.initial_function_values())
        std::visit(Overloaded { [&](FunctionTermValueView<GroundTag, StaticTag> v) { task->static_fterm_values.push_back(v); },
                                [&](FunctionTermValueView<GroundTag, FluentTag> v) { task->fluent_fterm_values.push_back(v); },
                                [&](FunctionTermValueView<GroundTag, TotalCostTag> v) { task->total_cost_fterm_value = v; } },
                   translate_grounded(fterm_value, builder, *task_context));

    /* Timed initial literals section: by time. */
    {
        auto timed_literals = std::vector<std::pair<double, urd::index<Literal<GroundTag, FluentTag>>>>();
        for (const auto timed_literal : element.timed_initial_literals())
            std::visit(Overloaded { [&](LiteralView<GroundTag, FluentTag> literal) { timed_literals.emplace_back(timed_literal.time(), literal.index()); },
                                    [](auto) { throw std::invalid_argument("A timed initial literal of a derived predicate."); } },
                       translate_grounded(timed_literal.literal(), builder, *task_context));
        std::ranges::stable_sort(timed_literals, {}, [](const auto& timed_literal) { return timed_literal.first; });
        for (const auto& [time, literal] : timed_literals)
        {
            auto record = checkout<TimedLiteral>(builder);
            record->time = time;
            record->literal = literal;
            task->timed_literals.push_back(task_context->insert(*record, builder).first);
        }
    }

    /* Goal section */

    if (element.goal().has_value())
    {
        task->goal = translate_grounded(element.goal().value(), builder, *task_context, *fdr_context);
    }
    else
    {
        // Create empty conjunctive condition
        auto conj_cond = checkout<ConjunctiveCondition<GroundTag>>(builder);
        task->goal = task_context->insert(*conj_cond, builder).first;
    }

    /* Metric section */
    auto metric = std::optional<urd::index<Metric>>();
    if (element.metric().has_value())
    {
        metric = translate_grounded(element.metric().value(), builder, *task_context);
        task->metric.emplace() = *metric;
    }
    else
    {
        task->metric = std::nullopt;
    }

    /* PPDDL's (reward) starts at 0 where the task gives it no initial value: the domain's (fluent where an effect
     * changes it), or the one its metric reads (declared by a task's :rewards). */
    {
        const auto valued =
            std::ranges::any_of(element.initial_function_values(), [](const auto value) { return value.function().function().name() == "reward"; });
        auto rewards = std::vector<FunctionViewVariant>();
        for (const auto function : domain.domain().functions<FluentTag>())
            rewards.emplace_back(function);
        for (const auto function : domain.domain().functions<StaticTag>())
            rewards.emplace_back(function);
        std::function<void(FunctionExpressionView<GroundTag>)> read = [&](FunctionExpressionView<GroundTag> expression)
        {
            std::visit(
                [&]<typename E>(const E& part)
                {
                    if constexpr (std::same_as<E, FunctionTermView<GroundTag, StaticTag>> || std::same_as<E, FunctionTermView<GroundTag, FluentTag>>)
                        rewards.emplace_back(part.function());
                    else if constexpr (std::same_as<E, UnaryOperatorView<GroundTag, ArithmeticOperatorKind>>)
                        read(part.operand());
                    else if constexpr (std::same_as<E, BinaryOperatorView<GroundTag, ArithmeticOperatorKind>>)
                    {
                        read(part.left_operand());
                        read(part.right_operand());
                    }
                    else if constexpr (std::same_as<E, MultiOperatorView<GroundTag, ArithmeticOperatorKind>>)
                    {
                        for (const auto operand : part.operands())
                            read(operand);
                    }
                },
                expression);
        };
        if (metric.has_value())
            read(task_context->view(*metric).fexpr());
        auto initialized = std::vector<std::string>();
        for (const auto& reward : rewards)
            std::visit(
                [&]<FactKind F>(FunctionView<F> function)
                {
                    if constexpr (std::same_as<F, TotalCostTag> || std::same_as<F, TotalTimeTag>)
                        return;
                    else
                    {
                        const auto tag = std::string(std::same_as<F, StaticTag> ? "static" : "fluent");
                        if (valued || std::string_view(function.name()) != "reward" || function.arity() != 0
                            || std::ranges::find(initialized, tag) != initialized.end())
                            return;
                        initialized.push_back(tag);
                        auto fterm = checkout<FunctionTerm<GroundTag, F>>(builder);
                        fterm->row =
                            to_binding(function, std::array<urd::index<Object>, 0> {}, builder, *task_context, [](urd::index<Object> object) { return object; })
                                .first.index();
                        auto fterm_value = checkout<FunctionTermValue<GroundTag, F>>(builder);
                        fterm_value->fterm = task_context->insert(*fterm, builder).first;
                        fterm_value->value = 0;
                        if constexpr (std::same_as<F, StaticTag>)
                            task->static_fterm_values.push_back(task_context->insert(*fterm_value, builder).first);
                        else
                            task->fluent_fterm_values.push_back(task_context->insert(*fterm_value, builder).first);
                    }
                },
                reward);
    }

    /* Structures section */
    translate_lifted(element.axioms(), builder, *task_context, task->axioms);

    /* PDDL 3: its domain's preferences, then its constraints and goal preferences, and their state formulas' derived
     * predicates and axioms (the domain's are its own) */
    for (const auto constraint : domain.domain().constraints())
        collect_preferences(constraint);
    for_each_action(domain.domain(),
                    [&](auto action)
                    {
                        for (const auto constraint : action.preferences())
                            collect_preferences(constraint);
                    });
    for_each_durative_action(domain.domain(),
                             [&](auto durative_action)
                             {
                                 for (const auto constraint : durative_action.start().preferences())
                                     collect_preferences(constraint);
                             });
    for_each_durative_action(domain.domain(),
                             [&](auto durative_action)
                             {
                                 for (const auto constraint : durative_action.end_preferences())
                                     collect_preferences(constraint);
                             });
    m_generated_count = domain.domain().derived_predicates().size();
    {
        auto translated = std::vector<Constraint<LiftedTag>>();
        if (const auto constraints = element.constraints())
            translate_constraints(constraints.value(), builder, *task_context, translated);
        if (element.goal().has_value())
            translate_preferences(element.goal().value(), true, builder, *task_context, translated);
        for (const auto& constraint : translated)
            task->constraints.emplace_back() = constraint;
    }
    for (const auto preference : m_preferences)
        task->preferences.emplace_back() = preference;
    for (const auto predicate : m_generated_predicates)
        insert_task_predicate(PredicateViewVariant(task_context->view(predicate)));
    for (const auto axiom : m_generated_axioms)
        task->axioms.emplace_back() = axiom;
    m_generated_predicates.clear();
    m_generated_axioms.clear();

    /* PPDDL: its probabilistic initial effects' outcomes, and its goal reward */
    for (const auto outcome : translate_initial_outcomes(element, builder, *task_context))
        task->initial_outcomes.emplace_back() = outcome;
    task->goal_reward = element.goal_reward();

    return PlanningTask<LiftedTag>(task_context->insert(*task, builder).first, std::move(fdr_context), task_context, std::move(domain), std::move(path));
}
}

/**
 * PDDL 3: formulas over the state trajectory and preferences.
 */

namespace tyr::formalism
{

void LokiToTyrTranslator::collect_variables(loki::formalism::TermView term,
                                            Builder& builder,
                                            Repository& context,
                                            urd::Store<urd::set<urd::index<Variable>>>& out)
{
    if (const auto* variable = std::get_if<loki::formalism::VariableView>(&term))
        out.insert(translate_common(*variable, builder, context));
}

void LokiToTyrTranslator::collect_variables(loki::formalism::FunctionExpressionView expression,
                                            Builder& builder,
                                            Repository& context,
                                            urd::Store<urd::set<urd::index<Variable>>>& out)
{
    std::visit(
        [&]<typename E>(const E& part)
        {
            if constexpr (std::is_same_v<E, loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::BinaryTag>>>)
            {
                collect_variables(part.left(), builder, context, out);
                collect_variables(part.right(), builder, context, out);
            }
            else if constexpr (std::is_same_v<E, loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::MultiTag>>>)
            {
                for (const auto arg : part.args())
                    collect_variables(arg, builder, context, out);
            }
            else if constexpr (std::is_same_v<E, loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::UnaryTag>>>)
            {
                collect_variables(part.expression(), builder, context, out);
            }
            else if constexpr (std::is_same_v<E, loki::formalism::FunctionTermView>)
            {
                for (const auto term : part.terms())
                    collect_variables(term, builder, context, out);
            }
        },
        expression);
}

void LokiToTyrTranslator::collect_variables(loki::formalism::ConditionView condition,
                                            Builder& builder,
                                            Repository& context,
                                            urd::Store<urd::set<urd::index<Variable>>>& out)
{
    std::visit(
        [&]<typename C>(const C& part)
        {
            if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::AndTag>>> || std::is_same_v<C, lf::EntityView<lf::Condition<lf::OrTag>>>)
            {
                for (const auto nested : part.conditions())
                    collect_variables(nested, builder, context, out);
            }
            else if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::LiteralTag>>>)
            {
                for (const auto term : part.literal().atom().terms())
                    collect_variables(term, builder, context, out);
            }
            else if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::NumericConstraintTag>>>
                               || std::is_same_v<C, lf::EntityView<lf::Condition<lf::ImplyTag>>>)
            {
                collect_variables(part.left(), builder, context, out);
                collect_variables(part.right(), builder, context, out);
            }
            else if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::TimedTag>>> || std::is_same_v<C, lf::EntityView<lf::Condition<lf::NotTag>>>
                               || std::is_same_v<C, lf::EntityView<lf::Condition<lf::PreferenceTag>>>)
            {
                collect_variables(part.condition(), builder, context, out);
            }
            else if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::ExistsTag>>>
                               || std::is_same_v<C, lf::EntityView<lf::Condition<lf::ForallTag>>>)
            {
                // Its own variables are bound inside it.
                auto inner = urd::Store<urd::set<urd::index<Variable>>> {};
                collect_variables(part.condition(), builder, context, inner);
                for (const auto parameter : part.parameters())
                    inner.erase(translate_common(parameter, builder, context));
                for (const auto variable : inner)
                    out.insert(variable);
            }
        },
        condition);
}

urd::index<Atom<LiftedTag, DerivedTag>>
LokiToTyrTranslator::derived_atom(PredicateView<DerivedTag> predicate, const std::vector<std::size_t>& positions, Builder& builder, Repository& context) const
{
    auto parameters = checkout<Parameters>(builder);
    parameters->variables = m_param_map.variables;
    auto atom = checkout<Atom<LiftedTag, DerivedTag>>(builder);
    atom->parameters = context.insert(*parameters, builder).first;
    atom->predicate = predicate;
    for (const auto position : positions)
        atom->terms.emplace_back() = Term(ParameterPosition(position));
    return context.insert(*atom, builder).first.index();
}

urd::index<Atom<LiftedTag, DerivedTag>>
LokiToTyrTranslator::state_atom(loki::formalism::ConditionView condition, bool negated, Builder& builder, Repository& context)
{
    // The variables it reads, in scope order.
    auto read = urd::Store<urd::set<urd::index<Variable>>> {};
    collect_variables(condition, builder, context, read);
    auto used = urd::flat_vector<urd::index<Variable>>();
    auto positions = std::vector<std::size_t>();
    for (std::size_t position = 0; position < m_param_map.variables.size(); ++position)
    {
        if (read.contains(m_param_map.variables[position]))
        {
            used.push_back(m_param_map.variables[position]);
            positions.push_back(position);
        }
    }

    auto predicate = checkout<Predicate<DerivedTag>>(builder);
    predicate->name = fmt::format("tyr-state-{}", m_generated_count++);
    predicate->arity = used.size();
    const auto predicate_view = context.insert(*predicate, builder).first;
    m_generated_predicates.push_back(predicate_view.index());
    const auto in_scope = derived_atom(predicate_view, positions, builder, context);

    // Its axioms, over the variables it reads; translated outside any durative action's time point.
    auto scope = std::exchange(m_param_map, ParameterPositionMapping());
    auto time = std::exchange(m_time, std::nullopt);
    auto duration_constraints = std::exchange(m_duration_constraints, {});
    m_param_map.push_parameters(used);
    auto own_positions = std::vector<std::size_t>(used.size());
    std::iota(own_positions.begin(), own_positions.end(), std::size_t { 0 });
    const auto head = derived_atom(predicate_view, own_positions, builder, context);
    const auto add_axiom = [&](urd::index<ConjunctiveCondition<LiftedTag>> body)
    {
        auto axiom = checkout<Axiom<LiftedTag>>(builder);
        axiom->variables = used;
        axiom->body = body;
        axiom->head = head;
        m_generated_axioms.push_back(context.insert(*axiom, builder).first.index());
    };
    if (!negated)
    {
        add_axiom(translate_lifted(condition, used, builder, context));
    }
    else
    {
        // The negation of a conjunction: an axiom per conjunct, negated.
        std::function<void(loki::formalism::ConditionView)> negate = [&](loki::formalism::ConditionView part)
        {
            std::visit(
                [&]<typename C>(const C& node)
                {
                    if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::AndTag>>>)
                    {
                        for (const auto nested : node.conditions())
                            negate(nested);
                    }
                    else if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::LiteralTag>>>)
                    {
                        auto body = checkout<ConjunctiveCondition<LiftedTag>>(builder);
                        body->variables = used;
                        std::visit(
                            [&]<FactKind F>(LiteralView<LiftedTag, F> literal)
                            {
                                auto negation = checkout<Literal<LiftedTag, F>>(builder);
                                negation->atom = literal.atom();
                                negation->polarity = !literal.polarity();
                                const auto inserted = context.insert(*negation, builder).first;
                                if constexpr (std::same_as<F, StaticTag>)
                                    body->static_literals.push_back(inserted);
                                else if constexpr (std::same_as<F, FluentTag>)
                                    body->fluent_literals.push_back(inserted);
                                else
                                    body->derived_literals.push_back(inserted);
                            },
                            translate_lifted(node.literal(), builder, context));
                        add_axiom(context.insert(*body, builder).first.index());
                    }
                    else if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::NumericConstraintTag>>>)
                    {
                        auto body = checkout<ConjunctiveCondition<LiftedTag>>(builder);
                        body->variables = used;
                        auto binary = checkout<BinaryOperator<LiftedTag, BooleanOperatorKind>>(builder);
                        binary->operation = ::tyr::formalism::negated(comparator_of(node.comparator()));
                        binary->left_operand = translate_lifted(node.left(), builder, context);
                        binary->right_operand = translate_lifted(node.right(), builder, context);
                        body->numeric_constraints.emplace_back() = context.insert(*binary, builder).first.index();
                        add_axiom(context.insert(*body, builder).first.index());
                    }
                    else
                    {
                        throw std::logic_error("A goal description of a constraint that is no conjunction of literals and numeric constraints.");
                    }
                },
                part);
        };
        negate(condition);
    }
    m_param_map = std::move(scope);
    m_time = time;
    m_duration_constraints = std::move(duration_constraints);
    return in_scope;
}

urd::index<Preference> LokiToTyrTranslator::translate_preference(std::string_view name, Builder& builder, Repository& context)
{
    auto preference = checkout<Preference>(builder);
    preference->name = std::string(name);
    const auto index = context.insert(*preference, builder).first.index();
    if (std::ranges::find(m_preference_names, name) == m_preference_names.end())
    {
        m_preferences.push_back(index);
        m_preference_names.emplace_back(name);
    }
    return index;
}

namespace
{
/* A record of a formula over the state trajectory, inserted: the formula. */

template<MultiConstraintOperator O>
Constraint<LiftedTag> make_multi(const std::vector<Constraint<LiftedTag>>& operands, Builder& builder, Repository& context)
{
    auto record = checkout<MultiConstraint<LiftedTag, O>>(builder);
    for (const auto& operand : operands)
        record->operands.emplace_back() = operand;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

template<QuantifiedConstraintOperator O>
Constraint<LiftedTag> make_quantified(const urd::flat_vector<urd::index<Variable>>& variables, const Constraint<LiftedTag>& operand, Builder& builder, Repository& context)
{
    auto record = checkout<QuantifiedConstraint<LiftedTag, O>>(builder);
    record->variables = variables;
    record->operand = operand;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

template<UnaryConstraintOperator O>
Constraint<LiftedTag> make_unary(const Constraint<LiftedTag>& operand, Builder& builder, Repository& context)
{
    auto record = checkout<UnaryConstraint<LiftedTag, O>>(builder);
    record->operand = operand;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

template<BinaryConstraintOperator O>
Constraint<LiftedTag> make_binary(const Constraint<LiftedTag>& left_operand, const Constraint<LiftedTag>& right_operand, Builder& builder, Repository& context)
{
    auto record = checkout<BinaryConstraint<LiftedTag, O>>(builder);
    record->left_operand = left_operand;
    record->right_operand = right_operand;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

template<BoundedConstraintOperator O>
Constraint<LiftedTag> make_bounded(ygg::float_t bound, const Constraint<LiftedTag>& operand, Builder& builder, Repository& context)
{
    auto record = checkout<BoundedConstraint<LiftedTag, O>>(builder);
    record->bound = bound;
    record->operand = operand;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

template<BoundedBinaryConstraintOperator O>
Constraint<LiftedTag> make_bounded_binary(ygg::float_t bound, const Constraint<LiftedTag>& left_operand, const Constraint<LiftedTag>& right_operand, Builder& builder, Repository& context)
{
    auto record = checkout<BoundedBinaryConstraint<LiftedTag, O>>(builder);
    record->bound = bound;
    record->left_operand = left_operand;
    record->right_operand = right_operand;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

template<IntervalConstraintOperator O>
Constraint<LiftedTag> make_interval(ygg::float_t lower, ygg::float_t upper, const Constraint<LiftedTag>& operand, Builder& builder, Repository& context)
{
    auto record = checkout<IntervalConstraint<LiftedTag, O>>(builder);
    record->lower = lower;
    record->upper = upper;
    record->operand = operand;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

template<IntervalBinaryConstraintOperator O>
Constraint<LiftedTag> make_interval_binary(ygg::float_t lower,
                                ygg::float_t upper,
                                const Constraint<LiftedTag>& left_operand,
                                const Constraint<LiftedTag>& right_operand,
                                Builder& builder,
                                Repository& context)
{
    auto record = checkout<IntervalBinaryConstraint<LiftedTag, O>>(builder);
    record->lower = lower;
    record->upper = upper;
    record->left_operand = left_operand;
    record->right_operand = right_operand;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

Constraint<LiftedTag> make_state(urd::index<Atom<LiftedTag, DerivedTag>> atom, Builder& builder, Repository& context)
{
    auto record = checkout<StateConstraint<LiftedTag>>(builder);
    record->atom = atom;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

Constraint<LiftedTag> make_preference(urd::index<Preference> preference, const Constraint<LiftedTag>& operand, Builder& builder, Repository& context)
{
    auto record = checkout<PreferenceConstraint<LiftedTag>>(builder);
    record->preference = preference;
    record->operand = operand;
    return Constraint<LiftedTag>(context.insert(*record, builder).first.index());
}

/// Whether a modal operator keeps its formula as it is while its operand at `position` holds (always, release's
/// second operand, ...): which value of a state formula there is the common one.
bool rests_holding(loki::formalism::ConstraintOperator operation, std::size_t position)
{
    using enum loki::formalism::ConstraintOperator;
    switch (operation)
    {
        case Always:
        case HoldDuring:
        case HoldAfter:
        case Historically:
        case WeakYesterday:
        case Triggers:
            return true;
        case Until:
            return position == 0;
        case Release:
            return position == 1;
        default:
            return false;
    }
}

/// The interval of an operator that takes one (interval lower upper), [0, infinity] where it is untimed.
std::pair<ygg::float_t, ygg::float_t> interval_of(const std::vector<ygg::float_t>& numbers)
{
    if (numbers.size() == 2)
        return { numbers[0], numbers[1] };
    return { 0, std::numeric_limits<ygg::float_t>::infinity() };
}
}

Constraint<LiftedTag> LokiToTyrTranslator::translate_constraint(loki::formalism::ConstraintView element, bool rest, Builder& builder, Repository& context)
{
    return std::visit(
        [&]<typename N>(const N& node) -> Constraint<LiftedTag>
        {
            if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::StateTag>>>)
            {
                // Where the common value of the state formula is true, its atom is its negation's (holding at the
                // uncommon bindings), negated.
                auto state = make_state(state_atom(node.condition(), rest, builder, context), builder, context);
                if (rest)
                    return make_unary<NotTag>(state, builder, context);
                return state;
            }
            else if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::AndTag>>> || std::is_same_v<N, lf::EntityView<lf::Constraint<lf::OrTag>>>)
            {
                auto operands = std::vector<Constraint<LiftedTag>>();
                for (const auto operand : node.constraints())
                    operands.push_back(translate_constraint(operand, rest, builder, context));
                if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::AndTag>>>)
                    return make_multi<AndTag>(operands, builder, context);
                else
                    return make_multi<OrTag>(operands, builder, context);
            }
            else if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::NotTag>>>)
            {
                return make_unary<NotTag>(translate_constraint(node.constraint(), rest, builder, context), builder, context);
            }
            else if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::ForallTag>>>
                               || std::is_same_v<N, lf::EntityView<lf::Constraint<lf::ExistsTag>>>)
            {
                auto variables = urd::flat_vector<urd::index<Variable>>();
                translate_common(node.parameters(), builder, context, variables);
                m_param_map.push_parameters(variables);
                const auto operand = translate_constraint(node.constraint(), rest, builder, context);
                m_param_map.pop_parameters(variables);
                if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::ForallTag>>>)
                    return make_quantified<ForallTag>(variables, operand, builder, context);
                else
                    return make_quantified<ExistsTag>(variables, operand, builder, context);
            }
            else if constexpr (std::is_same_v<N, lf::EntityView<lf::Constraint<lf::PreferenceTag>>>)
            {
                const auto preference = translate_preference(node.name().str(), builder, context);
                return make_preference(preference, translate_constraint(node.constraint(), rest, builder, context), builder, context);
            }
            else
            {
                using enum loki::formalism::ConstraintOperator;
                const auto operation = node.operation();
                auto numbers = std::vector<ygg::float_t>();
                for (const auto number : node.numbers())
                    numbers.push_back(number);
                auto operands = std::vector<Constraint<LiftedTag>>();
                auto position = std::size_t { 0 };
                for (const auto operand : node.constraints())
                {
                    operands.push_back(translate_constraint(operand, rests_holding(operation, position), builder, context));
                    ++position;
                }
                const auto [lower, upper] = interval_of(numbers);
                switch (operation)
                {
                    case AtEnd:
                        return make_unary<AtEndTag>(operands.at(0), builder, context);
                    case Always:
                        return make_unary<AlwaysTag>(operands.at(0), builder, context);
                    case Sometime:
                        return make_unary<SometimeTag>(operands.at(0), builder, context);
                    case AtMostOnce:
                        return make_unary<AtMostOnceTag>(operands.at(0), builder, context);
                    case Next:
                        return make_unary<NextTag>(operands.at(0), builder, context);
                    case WeakNext:
                        return make_unary<WeakNextTag>(operands.at(0), builder, context);
                    case Yesterday:
                        return make_unary<YesterdayTag>(operands.at(0), builder, context);
                    case WeakYesterday:
                        return make_unary<WeakYesterdayTag>(operands.at(0), builder, context);
                    case SometimeAfter:
                        return make_binary<SometimeAfterTag>(operands.at(0), operands.at(1), builder, context);
                    case SometimeBefore:
                        return make_binary<SometimeBeforeTag>(operands.at(0), operands.at(1), builder, context);
                    case Within:
                        return make_bounded<WithinTag>(numbers.at(0), operands.at(0), builder, context);
                    case HoldAfter:
                        return make_bounded<HoldAfterTag>(numbers.at(0), operands.at(0), builder, context);
                    case AlwaysWithin:
                        return make_bounded_binary<AlwaysWithinTag>(numbers.at(0), operands.at(0), operands.at(1), builder, context);
                    case HoldDuring:
                        return make_interval<HoldDuringTag>(numbers.at(0), numbers.at(1), operands.at(0), builder, context);
                    case Once:
                        return make_interval<OnceTag>(lower, upper, operands.at(0), builder, context);
                    case Historically:
                        return make_interval<HistoricallyTag>(lower, upper, operands.at(0), builder, context);
                    case Until:
                        return make_interval_binary<UntilTag>(lower, upper, operands.at(0), operands.at(1), builder, context);
                    case Release:
                        return make_interval_binary<ReleaseTag>(lower, upper, operands.at(0), operands.at(1), builder, context);
                    case Since:
                        return make_interval_binary<SinceTag>(lower, upper, operands.at(0), operands.at(1), builder, context);
                    case Triggers:
                        return make_interval_binary<TriggersTag>(lower, upper, operands.at(0), operands.at(1), builder, context);
                }
                throw std::invalid_argument("invalid loki::formalism::ConstraintOperator");
            }
        },
        element);
}

void LokiToTyrTranslator::translate_constraints(loki::formalism::ConstraintView element, Builder& builder, Repository& context, std::vector<Constraint<LiftedTag>>& out)
{
    if (const auto* conjunction = std::get_if<loki::formalism::EntityView<loki::formalism::Constraint<loki::formalism::AndTag>>>(&element))
    {
        for (const auto operand : conjunction->constraints())
            translate_constraints(operand, builder, context, out);
        return;
    }
    out.push_back(translate_constraint(element, false, builder, context));
}

void LokiToTyrTranslator::translate_preferences(loki::formalism::ConditionView element,
                                                bool at_end,
                                                Builder& builder,
                                                Repository& context,
                                                std::vector<Constraint<LiftedTag>>& out)
{
    std::visit(
        [&]<typename C>(const C& node)
        {
            if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::AndTag>>>)
            {
                for (const auto nested : node.conditions())
                    translate_preferences(nested, at_end, builder, context, out);
            }
            else if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::TimedTag>>>)
            {
                if (m_time.has_value() && node.time() == *m_time)
                    translate_preferences(node.condition(), at_end, builder, context, out);
            }
            else if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::PreferenceTag>>>)
            {
                auto operand = make_state(state_atom(node.condition(), false, builder, context), builder, context);
                if (at_end)
                    operand = make_unary<AtEndTag>(operand, builder, context);
                out.push_back(make_preference(translate_preference(node.name().str(), builder, context), operand, builder, context));
            }
            else if constexpr (std::is_same_v<C, lf::EntityView<lf::Condition<lf::ForallTag>>>)
            {
                // A universal preference: a preference per binding of its variables.
                auto variables = urd::flat_vector<urd::index<Variable>>();
                translate_common(node.parameters(), builder, context, variables);
                m_param_map.push_parameters(variables);
                auto inner = std::vector<Constraint<LiftedTag>>();
                translate_preferences(node.condition(), at_end, builder, context, inner);
                m_param_map.pop_parameters(variables);
                for (const auto& operand : inner)
                    out.push_back(make_quantified<ForallTag>(variables, operand, builder, context));
            }
        },
        element);
}

void LokiToTyrTranslator::collect_preferences(ConstraintView<LiftedTag> constraint)
{
    std::visit(
        [&]<typename R>(const urd::index_view<R, Repository>& node)
        {
            if constexpr (std::same_as<R, PreferenceConstraint<LiftedTag>>)
            {
                const auto preference = node.preference();
                const auto name = std::string(preference.name());
                if (std::ranges::find(m_preference_names, name) == m_preference_names.end())
                {
                    m_preferences.push_back(preference.index());
                    m_preference_names.push_back(name);
                }
                collect_preferences(node.operand());
            }
            else if constexpr (std::same_as<R, StateConstraint<LiftedTag>>) {}
            else if constexpr (std::same_as<R, MultiConstraint<LiftedTag, AndTag>> || std::same_as<R, MultiConstraint<LiftedTag, OrTag>>)
            {
                for (const auto operand : node.operands())
                    collect_preferences(operand);
            }
            else if constexpr (std::same_as<R, BinaryConstraint<LiftedTag, SometimeAfterTag>> || std::same_as<R, BinaryConstraint<LiftedTag, SometimeBeforeTag>>
                               || std::same_as<R, BoundedBinaryConstraint<LiftedTag, AlwaysWithinTag>> || std::same_as<R, IntervalBinaryConstraint<LiftedTag, UntilTag>>
                               || std::same_as<R, IntervalBinaryConstraint<LiftedTag, ReleaseTag>> || std::same_as<R, IntervalBinaryConstraint<LiftedTag, SinceTag>>
                               || std::same_as<R, IntervalBinaryConstraint<LiftedTag, TriggersTag>>)
            {
                collect_preferences(node.left_operand());
                collect_preferences(node.right_operand());
            }
            else
            {
                collect_preferences(node.operand());
            }
        },
        constraint);
}

}

namespace tyr::formalism
{

std::vector<urd::index<InitialOutcome>>
LokiToTyrTranslator::translate_initial_outcomes(const loki::formalism::TaskView& element, Builder& builder, Repository& context)
{
    // A number of the initial state: a constant expression over numbers and initial function values.
    const auto initial_value = [&](lf::FunctionTermView fterm) -> ygg::float_t
    {
        for (const auto value : element.initial_function_values())
        {
            if (value.function() != fterm)
                continue;
            const auto expression = value.value();
            if (const auto* number = std::get_if<lf::EntityView<lf::FunctionExpression<lf::NumberTag>>>(&expression))
                return number->value();
        }
        return std::numeric_limits<ygg::float_t>::quiet_NaN();
    };
    std::function<ygg::float_t(lf::FunctionExpressionView)> evaluate_initially = [&](lf::FunctionExpressionView expression) -> ygg::float_t
    {
        return std::visit(
            [&]<typename E>(const E& part) -> ygg::float_t
            {
                if constexpr (std::is_same_v<E, lf::EntityView<lf::FunctionExpression<lf::NumberTag>>>)
                    return part.value();
                else if constexpr (std::is_same_v<E, lf::FunctionTermView>)
                    return initial_value(part);
                else if constexpr (std::is_same_v<E, lf::EntityView<lf::FunctionExpression<lf::BinaryTag>>>)
                {
                    const auto left = evaluate_initially(part.left());
                    const auto right = evaluate_initially(part.right());
                    switch (part.operation())
                    {
                        case lf::BinaryArithmeticOperator::Add:
                            return left + right;
                        case lf::BinaryArithmeticOperator::Sub:
                            return left - right;
                        case lf::BinaryArithmeticOperator::Mul:
                            return left * right;
                        case lf::BinaryArithmeticOperator::Div:
                            return left / right;
                    }
                    throw std::logic_error("Unexpected operator.");
                }
                else if constexpr (std::is_same_v<E, lf::EntityView<lf::FunctionExpression<lf::MultiTag>>>)
                {
                    auto result = part.operation() == lf::MultiArithmeticOperator::Mul ? ygg::float_t { 1 } : ygg::float_t { 0 };
                    for (const auto arg : part.args())
                        result = part.operation() == lf::MultiArithmeticOperator::Mul ? result * evaluate_initially(arg) : result + evaluate_initially(arg);
                    return result;
                }
                else if constexpr (std::is_same_v<E, lf::EntityView<lf::FunctionExpression<lf::UnaryTag>>>)
                    return -evaluate_initially(part.expression());
                else
                    throw std::invalid_argument("A probabilistic initial effect's value reads ?duration or is-violated.");
            },
            expression);
    };

    auto result = std::vector<urd::index<InitialOutcome>>();
    auto choice = ygg::uint_t { 0 };
    for (const auto effect : element.initial_effects())
    {
        auto mass = ygg::float_t { 0 };
        const auto add_outcome = [&](ygg::float_t probability, std::optional<lf::EffectView> outcome_effect)
        {
            auto outcome = checkout<InitialOutcome>(builder);
            outcome->choice = choice;
            outcome->probability = probability;
            std::function<void(lf::EffectView)> add = [&](lf::EffectView current)
            {
                std::visit(
                    [&]<typename T>(const T& part)
                    {
                        if constexpr (std::is_same_v<T, lf::EntityView<lf::Effect<lf::AndTag>>>)
                        {
                            for (const auto nested : part.effects())
                                add(nested);
                        }
                        else if constexpr (std::is_same_v<T, lf::EntityView<lf::Effect<lf::LiteralTag>>>)
                        {
                            std::visit(Overloaded { [&](LiteralView<GroundTag, FluentTag> literal) { outcome->literals.push_back(literal); },
                                                    [](auto) { throw std::invalid_argument("A probabilistic initial effect on a derived predicate."); } },
                                       translate_grounded(part.literal(), builder, context));
                        }
                        else if constexpr (std::is_same_v<T, lf::EntityView<lf::Effect<lf::NumericTag>>>)
                        {
                            const auto current_value = initial_value(part.function());
                            const auto operand = evaluate_initially(part.expression());
                            auto value = operand;
                            switch (part.operation())
                            {
                                case lf::NumericEffectOperator::Assign:
                                    value = operand;
                                    break;
                                case lf::NumericEffectOperator::Increase:
                                    value = current_value + operand;
                                    break;
                                case lf::NumericEffectOperator::Decrease:
                                    value = current_value - operand;
                                    break;
                                case lf::NumericEffectOperator::ScaleUp:
                                    value = current_value * operand;
                                    break;
                                case lf::NumericEffectOperator::ScaleDown:
                                    value = current_value / operand;
                                    break;
                            }
                            std::visit(Overloaded { [&](FunctionTermView<GroundTag, FluentTag> fterm)
                                                    {
                                                        auto fterm_value = checkout<FunctionTermValue<GroundTag, FluentTag>>(builder);
                                                        fterm_value->fterm = fterm;
                                                        fterm_value->value = value;
                                                        outcome->fterm_values.push_back(context.insert(*fterm_value, builder).first);
                                                    },
                                                    [](auto)
                                                    { throw std::invalid_argument("A probabilistic initial effect on a function no effect changes."); } },
                                       translate_grounded(part.function(), builder, context));
                        }
                        else
                        {
                            throw std::logic_error("A probabilistic initial effect that is no conjunction of literals and numeric effects.");
                        }
                    },
                    current);
            };
            if (outcome_effect.has_value())
                add(*outcome_effect);
            result.push_back(context.insert(*outcome, builder).first.index());
        };
        for (const auto alternative : effect.alternatives())
        {
            mass += alternative.probability();
            add_outcome(alternative.probability(), alternative.effect());
        }
        // The rest of the mass: nothing happens.
        if (mass < 1 - ygg::FloatTolerance<ygg::float_t>::abs_epsilon)
            add_outcome(1 - mass, std::nullopt);
        ++choice;
    }
    return result;
}

}
