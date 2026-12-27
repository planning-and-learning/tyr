// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_TASKS_LIFTED_TASK_GROUNDER_DECL_HPP_
#define TYR_PLANNING_TASKS_LIFTED_TASK_GROUNDER_DECL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"

#include <cstdint>
#include <optional>
#include <urd/elements/concepts.hpp>

namespace tyr::planning
{

enum class GroundTaskInstantiationStatus : std::uint8_t
{
    SUCCESS,
    PROVEN_UNSOLVABLE,
};

struct GroundTaskInstantiationResult
{
    TaskPtr<GroundTag> task = nullptr;
    GroundTaskInstantiationStatus status = GroundTaskInstantiationStatus::PROVEN_UNSOLVABLE;
};

struct GroundTaskInstantiationOptions
{
    bool disable_invariant_synthesis = false;
    /// Used unless invariant synthesis is disabled. nullopt: greedy cover over all synthesized invariants. Otherwise
    /// exactly these invariants, in this order (see compute_mutex_groups_in_order). Each must be an invariant
    /// synthesize_invariants interned into the repository of the task's domain. Unlisted invariants are not used.
    std::optional<formalism::InvariantViewList> invariant_order = std::nullopt;
    /// Unless disabled, what cannot influence the goal is dropped: the variables and derived atoms it does not reach backwards,
    /// the effects on them and the actions left without effects. Plans of the ground task remain plans of the lifted one,
    /// but its states lack the dropped facts, and which are dropped depends on the task's goal. Tasks with parts the
    /// analysis does not cover (see restrict_to_goal_relevant) are left as they are.
    bool disable_goal_relevance = false;

    using fields = urd::Fields<urd::field<"disable_invariant_synthesis", &GroundTaskInstantiationOptions::disable_invariant_synthesis>,
                               urd::field<"invariant_order", &GroundTaskInstantiationOptions::invariant_order>,
                               urd::field<"disable_goal_relevance", &GroundTaskInstantiationOptions::disable_goal_relevance>>;
};

}

#endif
