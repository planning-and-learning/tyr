// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_METRIC_HPP_
#define TYR_SRC_PLANNING_METRIC_HPP_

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
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/symbolic_scope_builder.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <cmath>
#include <concepts>
#include <stdexcept>
#include <string>
#include <urd/elements/flat.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/builder.hpp>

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
/// not fixed yet: its pending part), through `scope` (begun in the state's temporal part).
template<TaskKind Kind>
SymbolicNodePosition symbolic_total_cost(const StateContext<Kind>& context, SymbolicScopeBuilder& scope)
{ return scope.total_cost(context.accumulators().total_cost); }

/// The metric's value in the state of `context` (its accumulators the plan's reaching it) as an expression over its
/// durations, through `scope` (begun in the state's temporal part): without a metric, the total-cost.
template<TaskKind Kind>
SymbolicNodePosition symbolic_metric(const StateContext<Kind>& context, SymbolicScopeBuilder& scope)
{
    const auto metric = context.task().task().metric();
    return metric ? evaluate<SymbolicNodePosition>(metric.value().fexpr(), context.with_symbolic(scope, Assume {})) : symbolic_total_cost(context, scope);
}

/// The metric's value in a state reached with `accumulators` (what its metric reads of total-cost and total-time):
/// without a metric, the total-cost (each transition costing one: ActionExecutor); not fixed where it reads a value that
/// depends on a duration not fixed yet. Canonical; std::runtime_error where it is not finite.
template<TaskKind Kind>
MetricValue evaluate_metric(const StateContext<Kind>& context, StateRepositoryBuilderStorage<Kind>& builders)
{
    const auto& timeline = context.timeline();
    auto result = MetricValue {};
    if (!timeline.values().empty() || timeline.pending_total_cost().has_value())
    {
        // A scope of the worker's builder storage (emptied, its buffers kept).
        auto scope = ygg::formalism::checkout<SymbolicScope>(builders);
        scope->begin(urd::record(timeline));
        const auto value = scope->number_of(symbolic_metric(context, *scope));
        if (!value.has_value())
            return MetricValue { 0, false };
        result.value = *value;
    }
    else if (const auto metric = context.task().task().metric(); metric.has_value())
        result.value = evaluate(metric->fexpr(), context);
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

/// The metric of a successor state being built (of `repository`), reached with `accumulators`.
template<TaskKind Kind>
MetricValue evaluate_successor_metric(const StateRepository<Kind>& repository,
                                      const urd::builder<State<Kind>, StateRepository<Kind>>& state,
                                      const Accumulators& accumulators)
{ return evaluate_metric(StateContext<Kind> { repository, state, accumulators }, repository.builders()); }

}

#endif
