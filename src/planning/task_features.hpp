// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_TASK_FEATURES_HPP_
#define TYR_SRC_PLANNING_TASK_FEATURES_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace tyr::planning
{

/// What the task asks of an environment (TaskFeatures; alike ground and lifted), as its requirements and its domain's
/// say: a parser sets them from what a task uses (a oneof needs :non-deterministic, a probabilistic effect
/// :probabilistic-effects, a durative action :durative-actions, a timed initial literal :timed-initial-literals), and one
/// built by hand states them itself. Only a temporal task's transitions keep a temporal network in their states;
/// elsewhere a state is its facts and numeric values, so outcomes of equal facts are equal.
template<TaskKind Kind>
TaskFeatures task_features(const Task<Kind>& task)
{
    const auto view = task.task();
    const auto requires_kind = [&view](formalism::RequirementKind kind)
    {
        const auto declares = [kind](const auto& requirements) { return std::ranges::find(requirements, kind) != std::ranges::end(requirements); };
        return declares(view.requirements()) || declares(view.domain().requirements());
    };
    return TaskFeatures { requires_kind(formalism::RequirementKind::NonDeterministic),
                          requires_kind(formalism::RequirementKind::ProbabilisticEffects),
                          requires_kind(formalism::RequirementKind::DurativeActions) || requires_kind(formalism::RequirementKind::TimedInitialLiterals) };
}

/// `task`, unless it is temporal: std::invalid_argument then, for a heuristic named `heuristic` whose relaxation reads no
/// durative action, open action or timed initial literal, and so is not defined on the task's states.
template<TaskKind Kind>
TaskPtr<Kind> non_temporal(TaskPtr<Kind> task, std::string_view heuristic)
{
    if (task_features(*task).temporal)
        throw std::invalid_argument(std::string(heuristic)
                                    + ": the task is temporal (a durative action or a timed initial literal), on whose states the "
                                      "relaxation it computes is not defined.");
    return task;
}

}

#endif
