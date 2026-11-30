// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_METRIC_HPP_
#define TYR_SRC_PLANNING_METRIC_HPP_

#include "task_features.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/symbolic.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <cmath>
#include <concepts>
#include <stdexcept>
#include <string>
#include <string_view>
#include <urd/elements/flat.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// The metric's value in a state: a number, or, where it depends on a duration not fixed yet (`fixed` false), none
/// (`value` 0: the node's metric_expression gives it).
struct MetricValue
{
    ygg::float_t value = 0;
    bool fixed = true;
};

/// The total-cost of the plan reaching the state of `context` (its accumulator's, and the part that depends on durations
/// not fixed yet: its auxiliary values), through `scope` (begun in the state's temporal part).
template<TaskKind Kind>
SymbolicTerm symbolic_total_cost(const StateContext<Kind>& context, SymbolicScope& scope)
{
    auto total = SymbolicTerm { true, context.accumulators().total_cost, 0 };
    for (const auto& value : context.temporal_storage().parts().auxiliary_values)
        total = scope.combine(SymbolicKind::ADD, total, scope.auxiliary(value.fterm, 0));
    return total;
}

/// The metric's value in the state of `context` (its accumulators the plan's reaching it) as an expression over its
/// durations, through `scope` (begun in the state's temporal part): without a metric, the total-cost.
template<TaskKind Kind>
SymbolicTerm symbolic_metric(StateContext<Kind> context, SymbolicScope& scope)
{
    context.set_symbolic(&scope);
    const auto metric = context.task().task().metric();
    return metric ? evaluate_symbolic(metric.value().fexpr(), context) : symbolic_total_cost(context, scope);
}

/// The metric's value in a state reached with `accumulators` (what its metric reads of total-cost and total-time):
/// without a metric, the total-cost (each transition costing one: ActionExecutor); not fixed where it reads a value that
/// depends on a duration not fixed yet. Canonical; std::runtime_error where it is not finite.
template<TaskKind Kind>
MetricValue evaluate_metric(const StateContext<Kind>& context)
{
    const auto& parts = context.temporal_storage().parts();
    auto result = MetricValue {};
    if (!parts.values.empty() || !parts.auxiliary_values.empty())
    {
        // ponytail: a scope per evaluation (its pools allocate) in states with values that depend on durations only.
        auto scope = SymbolicScope();
        scope.begin(parts, SymbolicMode::ASSUME);
        const auto term = symbolic_metric(context, scope);
        if (!term.constant)
            return MetricValue { 0, false };
        result.value = term.value;
    }
    else if (const auto accumulator = context.task().metric_accumulator(); accumulator.has_value())
    {
        result.value = *accumulator == MetricAccumulator::TOTAL_TIME ? context.accumulators().total_time : context.accumulators().total_cost;
    }
    else
    {
        result.value = evaluate(context.task().task().metric().value().fexpr(), context);
    }
    result.value = ygg::FloatTolerance<ygg::float_t>::canonicalize(result.value);
    if (!std::isfinite(result.value))
        throw std::runtime_error("The metric's value is not finite.");
    return result;
}

/// The accumulators of a task's initial state: its initial total-cost (0 where it gives none) and total-time 0.
template<TaskKind Kind>
Accumulators initial_accumulators(const Task<Kind>& task)
{
    auto accumulators = Accumulators {};
    for (const auto value : task.task().auxiliary_fterm_values())
    {
        if (task.is_total_time(value.fterm().function().index()))
            accumulators.total_time = value.value();
        else
            accumulators.total_cost = value.value();
    }
    return accumulators;
}

/// The metric of a successor state being built (of `repository`), reached with `accumulators`.
template<TaskKind Kind>
MetricValue evaluate_successor_metric(const StateRepository<Kind>& repository,
                                      const urd::builder<State<Kind>, StateRepository<Kind>>& state,
                                      const Accumulators& accumulators)
{ return evaluate_metric(StateContext<Kind> { repository, state, accumulators }); }

/// Whether a ground expression reads an accumulator (total-cost, total-time).
inline bool reads_accumulators(formalism::FunctionExpressionView<GroundTag> expression)
{
    return std::visit(
        [&]<typename E>(const E& part) -> bool
        {
            if constexpr (std::same_as<E, formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag>>)
            {
                return true;
            }
            else if constexpr (std::same_as<E, formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                return reads_accumulators(part.operand());
            }
            else if constexpr (std::same_as<E, formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                return reads_accumulators(part.left_operand()) || reads_accumulators(part.right_operand());
            }
            else if constexpr (std::same_as<E, formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                return std::ranges::any_of(part.operands(), [](const auto operand) { return reads_accumulators(operand); });
            }
            else
            {
                return false;
            }
        },
        expression);
}

/// Whether a ground expression reads is-violated.
inline bool reads_preferences(formalism::FunctionExpressionView<GroundTag> expression)
{
    return std::visit(
        [&]<typename E>(const E& part) -> bool
        {
            if constexpr (std::same_as<E, formalism::PreferenceView>)
                return true;
            else if constexpr (std::same_as<E, formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
                return reads_preferences(part.operand());
            else if constexpr (std::same_as<E, formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
                return reads_preferences(part.left_operand()) || reads_preferences(part.right_operand());
            else if constexpr (std::same_as<E, formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
                return std::ranges::any_of(part.operands(), [](const auto operand) { return reads_preferences(operand); });
            else
                return false;
        },
        expression);
}

/// What the searches take (they minimize one path value per state, a node's metric): std::invalid_argument, its message
/// prefixed by `name`, for a task that maximizes its metric (a node's and a plan's cost() is its negation, for searches
/// written for it), or whose metric combines an accumulator (total-cost, total-time) with more than itself.
template<TaskKind Kind>
void require_search_metric(const Task<Kind>& task, std::string_view name)
{
    const auto metric = task.task().metric();
    const auto domain = task.task().domain();
    const auto functions = durative_functions(domain);
    const auto symbolic_cost = reads_durations_in_costs(domain, functions);
    if ((!metric.has_value() && symbolic_cost) || (metric.has_value() && reads_durations(metric->fexpr(), functions, symbolic_cost)))
        throw std::invalid_argument(std::string(name)
                                    + "::find_solution(...): the task's metric may depend on durations not fixed yet, which a search that keeps one "
                                      "number per state does not order nodes by (a node's metric_expression and a plan's schedule give it).");
    if (!metric.has_value())
        return;
    if (metric->optimization_direction() == formalism::OptimizationDirection::Maximize)
        throw std::invalid_argument(std::string(name)
                                    + "::find_solution(...): the task maximizes its metric, which no search here does yet (they minimize; a node's "
                                      "cost() is the metric negated).");
    const auto fexpr = metric->fexpr();
    if (reads_preferences(fexpr))
        throw std::invalid_argument(std::string(name)
                                    + "::find_solution(...): the task's metric reads is-violated, the violations of its preferences where the plan "
                                      "ends, which a search that keeps one path value per state does not order nodes by (a node's metric gives it).");
    if (!std::holds_alternative<formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag>>(fexpr) && reads_accumulators(fexpr))
        throw std::invalid_argument(std::string(name)
                                    + "::find_solution(...): the task's metric combines total-cost or total-time with more, which a search that keeps "
                                      "one path value per state does not order nodes by (a node's metric and accumulators give it).");
}

}

#endif
