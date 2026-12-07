// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HANDLES_HPP_
#define TYR_PLANNING_HANDLES_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <concepts>
#include <stdexcept>
#include <string>
#include <string_view>

// What an algorithm (a search, a heuristic) takes beyond the branching of its environment, which the environment checks
// (supports<E>). An algorithm declares it on itself; require_handled checks a task against it when the algorithm is set
// up. The metric a search minimizes is checked alike for every search (require_search_metric, src/planning/search_metric.hpp: where a search orders nodes by
// it).

namespace tyr::planning
{

/// An algorithm that declares what it takes: `algorithm_name` (how its errors name it) and `handles_temporal` (whether
/// it takes a temporal task: durative actions, timed initial literals, states with a temporal network).
template<typename A>
concept DeclaresHandled = requires {
    { A::algorithm_name } -> std::convertible_to<std::string_view>;
    { A::handles_temporal } -> std::convertible_to<bool>;
};

/// Whether algorithm A takes `task`.
template<DeclaresHandled A, TaskKind Kind>
bool handles(formalism::TaskView<Kind> task)
{ return A::handles_temporal || !formalism::is_temporal(task); }

/// Throws std::invalid_argument, naming A and what it does not take, unless algorithm A takes `task`.
template<DeclaresHandled A, TaskKind Kind>
void require_handled(formalism::TaskView<Kind> task)
{
    if (!handles<A, Kind>(task))
        throw std::invalid_argument(std::string(A::algorithm_name)
                                    + ": the task is temporal (a durative action or a timed initial literal), which it does not take.");
}

/// `task`, if algorithm A takes it (require_handled otherwise throws): what an algorithm's constructor hands on.
template<DeclaresHandled A, TaskKind Kind>
TaskPtr<Kind> handled(TaskPtr<Kind> task)
{
    require_handled<A, Kind>(task->task());
    return task;
}

}

#endif
