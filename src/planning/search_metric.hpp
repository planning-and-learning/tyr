// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SEARCH_METRIC_HPP_
#define TYR_SRC_PLANNING_SEARCH_METRIC_HPP_

// What a search that keeps one value per state (a path's, ordered by the metric) requires of a task's metric, checked
// where such a search starts: a property of those searches, not of the task, which every other use of it (BrFS, IW, the
// nature environments, other solvers) takes as it is. The metric's own properties are its view's (metric_view.hpp).
// Private to tyr's searches.

#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <stdexcept>
#include <string>
#include <string_view>

namespace tyr::planning
{

/// What a search ordering nodes by the metric takes (it minimizes one path value per state, a node's metric):
/// std::invalid_argument, its message prefixed by `name`, for a task that maximizes its metric (a node's and a plan's
/// cost() is its negation, for searches written for it), whose metric reads is-violated, or whose metric combines an
/// accumulator (total-cost, total-time) with more than itself. A metric that depends on durations not fixed yet shows on
/// a node (metric_fixed): its cost() raises where a search reads it.
template<TaskKind Kind>
void require_search_metric(const Task<Kind>& task, std::string_view name)
{
    const auto metric = task.task().metric();
    if (!metric.has_value())
        return;
    if (metric->optimization_direction() == formalism::OptimizationDirection::Maximize)
        throw std::invalid_argument(std::string(name)
                                    + "::find_solution(...): the task maximizes its metric, which no search here does yet (they minimize; a node's "
                                      "cost() is the metric negated).");
    if (metric->reads_preferences())
        throw std::invalid_argument(std::string(name)
                                    + "::find_solution(...): the task's metric reads is-violated, the violations of its preferences where the plan "
                                      "ends, which a search that keeps one path value per state does not order nodes by (a node's metric gives it).");
    if (!metric->is_accumulator() && metric->reads_accumulators())
        throw std::invalid_argument(std::string(name)
                                    + "::find_solution(...): the task's metric combines total-cost or total-time with more, which a search that keeps "
                                      "one path value per state does not order nodes by (a node's metric and accumulators give it).");
}

}

#endif
