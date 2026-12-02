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
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability.hpp"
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

/// A metric's expression in a state, its function terms read as NumericEvaluation reads them; total-cost and
/// total-time the plan's (its accumulators).
template<TaskKind Kind>
struct MetricEvaluation : NumericEvaluation<Kind>
{
    template<typename Leaf>
    ygg::float_t leaf(const Leaf& part) const
    {
        if constexpr (std::same_as<Leaf, formalism::FunctionTermView<GroundTag, formalism::TotalCostTag>>)
            return this->context->accumulators().total_cost;
        else if constexpr (std::same_as<Leaf, formalism::FunctionTermView<GroundTag, formalism::TotalTimeTag>>)
            return this->context->accumulators().total_time;
        else
            return NumericEvaluation<Kind>::leaf(part);
    }
};

/// The metric's value in a state reached with the context's accumulators (what its metric reads of total-cost and
/// total-time): without a metric, the total-cost (each transition costing one: apply_fired_effects). Canonical;
/// std::runtime_error where it is not finite.
template<TaskKind Kind>
ygg::float_t evaluate_metric(const StateContext<Kind>& context)
{
    auto value = context.accumulators().total_cost;  // PDDL: without a metric, a plan's cost.
    if (const auto metric = context.task().task().metric(); metric.has_value())
    {
        auto algebra = MetricEvaluation<Kind> { { {}, &context } };
        value = formalism::fold(metric->fexpr(), algebra);
    }
    value = ygg::FloatTolerance<ygg::float_t>::canonicalize(value);
    if (!std::isfinite(value))
        throw std::runtime_error("The metric's value is not finite.");
    return value;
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
ygg::float_t evaluate_successor_metric(const StateRepository<Kind>& repository,
                                       const urd::builder<State<Kind>, StateRepository<Kind>>& state,
                                       const Accumulators& accumulators)
{ return evaluate_metric(StateContext<Kind> { repository, state, accumulators }); }

}

#endif
