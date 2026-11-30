// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_REQUIREMENTS_HPP_
#define TYR_FORMALISM_PLANNING_REQUIREMENTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"

#include <algorithm>

namespace tyr::formalism
{

/// Whether `task` or its domain declares `requirement`. loki sets a task's requirements from what it uses (a oneof
/// :non-deterministic, a probabilistic effect or initial state :probabilistic-effects, a constraint :constraints, ...);
/// a task built by hand states them itself.
template<TaskKind Kind>
bool declares(TaskView<Kind> task, RequirementKind requirement)
{
    return std::ranges::find(task.requirements(), requirement) != std::ranges::end(task.requirements())
           || std::ranges::find(task.domain().requirements(), requirement) != std::ranges::end(task.domain().requirements());
}

/// Whether an effect of `task` is a oneof: a transition may have several outcomes without probabilities.
template<TaskKind Kind>
bool has_oneof(TaskView<Kind> task)
{
    return declares(task, RequirementKind::NonDeterministic);
}

/// Whether an effect or the initial state of `task` is probabilistic: outcomes have probabilities.
template<TaskKind Kind>
bool is_probabilistic(TaskView<Kind> task)
{
    return declares(task, RequirementKind::ProbabilisticEffects);
}

/// Whether `task` is temporal: a durative action or a timed initial literal, so its states carry a temporal network.
template<TaskKind Kind>
bool is_temporal(TaskView<Kind> task)
{
    return declares(task, RequirementKind::DurativeActions) || declares(task, RequirementKind::TimedInitialLiterals);
}

/// Whether `task` has formulas over the state trajectory or preferences (PDDL 3), so its states carry monitors.
template<TaskKind Kind>
bool has_trajectory_constraints(TaskView<Kind> task)
{
    return declares(task, RequirementKind::Constraints) || declares(task, RequirementKind::TrajectoryFormulas)
           || declares(task, RequirementKind::Preferences);
}

}

#endif
