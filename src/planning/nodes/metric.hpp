// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_NODES_METRIC_HPP_
#define TYR_SRC_PLANNING_NODES_METRIC_HPP_

#include "tyr/formalism/expression_fold.hpp"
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
#include "tyr/planning/monitors/monitor_program.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/symbolic_scope.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <cstddef>
#include <cmath>
#include <concepts>
#include <stdexcept>
#include <span>
#include <string>
#include <urd/elements/flat.hpp>
#include <variant>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/builder.hpp>

namespace tyr::planning
{

/// The metric's value in a state: a number, or, where it depends on a duration not fixed yet or reads is-violated (the
/// plan's violations, decided where it ends), none: `fixed` false, `value` 0 (the node's metric_expression gives it).
struct MetricValue
{
    ygg::float_t value = 0;
    bool fixed = true;
};

/// The total-cost of the plan reaching the state of `context` (its accumulator's, and the part that depends on durations
/// not fixed yet: its pending part), through `scope` (begun in the state's temporal part).
template<TaskKind Kind>
SymbolicNodePosition symbolic_total_cost(const StateContext<Kind>& context, SymbolicScope& scope)
{ return scope.total_cost(context.accumulators().total_cost); }

/// The position of `preference` among its task's preferences (Task.task().preferences()): what violations are listed by.
template<TaskKind Kind>
std::size_t preference_position(const Task<Kind>& task, formalism::PreferenceView preference)
{
    const auto preferences = task.task().preferences();
    for (std::size_t position = 0; position < preferences.size(); ++position)
        if (preferences[position].index() == preference.index())
            return position;
    throw std::logic_error("is-violated of a preference its task does not have.");
}

/// A metric's expression in a state, as `inner` (NumericEvaluation, SymbolicEvaluation) values a function expression's:
/// its function terms read as inner reads them; total-cost and total-time the plan's (its accumulators; total-cost
/// through the scope where it depends on durations not fixed yet), is-violated the plan's violations of the preference
/// (`violations`, by position: preference_position).
template<TaskKind Kind, formalism::ArithmeticAlgebra Inner>
struct MetricEvaluation
{
    using Value = typename Inner::Value;

    Inner inner;
    std::span<const ygg::float_t> violations;

    Value number(ygg::float_t value) const { return inner.number(value); }

    Value operation(formalism::ArithmeticOperatorKind operation, const Value& left, const Value& right) const { return inner.operation(operation, left, right); }

    template<typename Leaf>
    Value leaf(const Leaf& part) const
    {
        const auto& context = *inner.context;
        if constexpr (std::same_as<Leaf, formalism::FunctionTermView<GroundTag, formalism::TotalCostTag>>)
        {
            // Its accumulator's, and the part that depends on durations not fixed yet.
            if constexpr (std::same_as<Value, SymbolicNodePosition>)
                return symbolic_total_cost(context, *context.symbolic());
            else
                return context.accumulators().total_cost;
        }
        else if constexpr (std::same_as<Leaf, formalism::FunctionTermView<GroundTag, formalism::TotalTimeTag>>)
            return number(context.accumulators().total_time);
        else if constexpr (std::same_as<Leaf, formalism::PreferenceView>)
            return number(violations[preference_position(context.task(), part)]);
        else
            return inner.leaf(part);
    }
};

/// The violations the metric reads if the plan ends in the state of `context` (its preferences', by position:
/// preference_violations, stepped by `monitors`); none where it reads no is-violated.
template<TaskKind Kind>
std::vector<ygg::float_t> metric_violations(const StateContext<Kind>& context, const MonitorProgram<Kind>& monitors)
{
    if (const auto metric = context.task().task().metric(); metric.has_value() && metric->reads_preferences())
        return preference_violations(context, monitors);
    return {};
}

/// The metric's value in the state of `context` (its accumulators the plan's reaching it, `violations` its
/// preferences': preference_violations) as an expression over its durations, through `scope` (begun in the state's
/// temporal part): without a metric, the total-cost.
template<TaskKind Kind>
SymbolicNodePosition symbolic_metric(const StateContext<Kind>& context, SymbolicScope& scope, std::span<const ygg::float_t> violations)
{
    const auto metric = context.task().task().metric();
    if (!metric.has_value())
        return symbolic_total_cost(context, scope);
    const auto symbolic = context.with_symbolic(scope, Assume {});
    auto algebra = MetricEvaluation<Kind, SymbolicEvaluation<Kind>> { SymbolicEvaluation<Kind> { &symbolic }, violations };
    return formalism::fold(metric->fexpr(), algebra);
}

/// The metric's value in a state reached with `accumulators` (what its metric reads of total-cost and total-time), its
/// preferences violated `violations` times (preference_violations, if the plan ends there): without a metric, the
/// total-cost (each transition costing one: ActionExecutor); not fixed where it reads a value that depends on a duration
/// not fixed yet. Canonical; std::runtime_error where it is not finite.
template<TaskKind Kind>
MetricValue evaluate_metric(const StateContext<Kind>& context, StateRepositoryBuffers& buffers, std::span<const ygg::float_t> violations)
{
    const auto& timeline = context.timeline();
    auto result = MetricValue {};
    if (!timeline.values().empty() || timeline.pending_total_cost().has_value())
    {
        // A scope of the worker's buffers (emptied, its buffers kept).
        auto scope = buffers.draw<SymbolicScope>();
        scope->begin(urd::record(timeline));
        const auto value = scope->number_of(symbolic_metric(context, *scope, violations));
        if (!value.has_value())
            return MetricValue { 0, false };
        result.value = *value;
    }
    else if (const auto metric = context.task().task().metric(); metric.has_value())
    {
        auto algebra = MetricEvaluation<Kind, NumericEvaluation<Kind>> { NumericEvaluation<Kind> { {}, &context }, violations };
        result.value = formalism::fold(metric->fexpr(), algebra);
    }
    else
        result.value = context.accumulators().total_cost;  // PDDL: without a metric, a plan's cost.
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
    if (const auto value = task.task().total_cost_fterm_value(); value.has_value())
        accumulators.total_cost = value->value();
    return accumulators;
}

/// A node's metric: evaluate_metric where the metric reads no is-violated; not fixed where it does (the violations are
/// the plan's, decided where it ends: a node's metric_expression, given the monitor program, gives it).
template<TaskKind Kind>
MetricValue evaluate_metric(const StateContext<Kind>& context, StateRepositoryBuffers& buffers)
{
    if (const auto metric = context.task().task().metric(); metric.has_value() && metric->reads_preferences())
        return MetricValue { 0, false };
    return evaluate_metric(context, buffers, std::span<const ygg::float_t> {});
}

/// The metric of a successor state being built (of `repository`), reached with `accumulators`.
template<TaskKind Kind>
MetricValue evaluate_successor_metric(const StateRepository<Kind>& repository,
                                      const urd::builder<State<Kind>, StateRepository<Kind>>& state,
                                      const Accumulators& accumulators)
{ return evaluate_metric(StateContext<Kind> { repository, state, accumulators }, repository.buffers()); }

}

#endif
