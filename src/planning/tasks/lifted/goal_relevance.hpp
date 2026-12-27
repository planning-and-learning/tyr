// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_TASKS_LIFTED_GOAL_RELEVANCE_HPP_
#define TYR_SRC_PLANNING_TASKS_LIFTED_GOAL_RELEVANCE_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <memory>
#include <optional>

namespace tyr::planning
{

/// A ground task with the repository that holds its records and its FDR context.
struct GoalRelevantTask
{
    formalism::TaskView<GroundTag> task;
    std::shared_ptr<formalism::Repository> repository;
    std::shared_ptr<formalism::FDRContext> fdr_context;
};

/// The part of `task` that can influence its goal, in a repository of its own over `domain_repository` (its variables and
/// atoms are numbered from 0, as states need them): the FDR variables and derived atoms the goal reaches backwards through
/// the conditions of the actions' effects and the axioms, the effects on them, and the actions and axioms left. Its plans
/// are plans of `task`, and its optimal ones are optimal there (action costs are nonnegative).
///
/// Numeric effects are not analyzed: each is kept, with its action and all that action needs.
///
/// None where nothing is irrelevant, or where the task has parts not analyzed: durative actions, choices of nature, timed
/// literals, probabilistic initial effects, a goal reward or a metric to maximize.
std::optional<GoalRelevantTask> restrict_to_goal_relevant(formalism::TaskView<GroundTag> task, const formalism::Repository& domain_repository);

}

#endif
