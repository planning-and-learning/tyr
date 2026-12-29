// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_PLANNING_HPP_
#define TYR_PYTHON_PLANNING_PLANNING_HPP_

#include "pytyr/formalism/conversions.hpp"
#include "pytyr/module.hpp"
#include "pytyr/planning/axioms/axiom_evaluator.hpp"
#include "pytyr/planning/heuristics/heuristics.hpp"
#include "pytyr/planning/module.hpp"
#include "pytyr/planning/nodes/nodes.hpp"
#include "pytyr/planning/states/states.hpp"
#include "pytyr/planning/strategies/goal.hpp"
#include "pytyr/planning/strategies/pruning.hpp"
#include "pytyr/planning/successors/successor_generator.hpp"
#include "pytyr/planning/successors/successors.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/stl/chrono.h>
#include <nanobind/stl/function.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager.hpp>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/brfs.hpp>
#include <tyr/planning/environments/deterministic/algorithms/brfs/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp>
#include <tyr/planning/environments/deterministic/algorithms/gbfs_lazy/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw/novelty_table.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw/pruning_strategy.hpp>
#include <tyr/planning/environments/deterministic/algorithms/search_space/search_node.hpp>
#include <tyr/planning/environments/deterministic/algorithms/serialized.hpp>
#include <tyr/planning/environments/deterministic/algorithms/serialized/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/serialized/statistics.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw/statistics.hpp>
#include <tyr/planning/environments/deterministic/algorithms/state_routing/dist_hash.hpp>
#include <tyr/planning/environments/deterministic/algorithms/statistics.hpp>
#include <tyr/planning/heuristics/lmcut.hpp>
#include <tyr/planning/heuristics/rpg_add.hpp>
#include <tyr/planning/heuristics/rpg_ff.hpp>
#include <tyr/planning/heuristics/rpg_max.hpp>
#include <tyr/planning/landmarks.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/states/storages/policies/policy.hpp>
#include <tyr/planning/states/unextended_state_builder.hpp>
#include <tyr/planning/states/worker_state_index.hpp>
#include <tyr/planning/strategies/goal.hpp>
#include <tyr/planning/strategies/pruning.hpp>
#include <tyr/planning/tasks/ground/task.hpp>
#include <tyr/planning/tasks/lifted/task.hpp>
#include <tyr/planning/tasks/task.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/sequences/sequence.hpp>
#include <urd/python/values/dense_set.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::planning
{

/// The classes bound identically for both task kinds that are no environment's own.
template<TaskKind Kind>
void bind_kind_definitions(nb::module_& m)
{
    bind_states<Kind>(m);
    bind_successors<Kind>(m);
    bind_axiom_evaluator<Kind>(m, "AxiomEvaluator");
    bind_state_repository<Kind>(m, "StateRepository");
    bind_nodes<Kind>(m);
    bind_successor_generator<Kind>(m, "SuccessorGenerator");
    bind_goal_strategy<Kind>(m, "GoalStrategy");
    bind_conjunctive_goal_strategy<Kind>(m, "ConjunctiveGoalStrategy");
    bind_exhaustive_goal_strategy<Kind>(m, "ExhaustiveGoalStrategy");
    bind_pruning_strategy<Kind>(m, "PruningStrategy");
    bind_heuristic<Kind>(m, "Heuristic");
    bind_blind_heuristic<Kind>(m, "BlindHeuristic");
    bind_task_heuristic<Kind, MaxRPGHeuristic<Kind>>(m, "MaxRPGHeuristic");
    bind_task_heuristic<Kind, AddRPGHeuristic<Kind>>(m, "AddRPGHeuristic");
    bind_task_heuristic<Kind, FFRPGHeuristic<Kind>>(m, "FFRPGHeuristic");
    bind_task_heuristic<Kind, LMCutHeuristic<Kind>>(m, "LMCutHeuristic");
    bind_goal_count_heuristic<Kind>(m, "GoalCountHeuristic");
    bind_landmark_count_heuristic<Kind>(m, "LandmarkCountHeuristic");
    m.def("compute_fact_landmarks",
          &compute_fact_landmarks<Kind>,
          nb::arg("task"),
          nb::arg("state"),
          nb::arg("positive_normal_form") = default_positive_normal_form<Kind>,
          nb::arg("goal") = nb::none(),
          "The fact landmarks of the plans from the state to the goal (by default the task's), or None if the goal is unreachable in the "
          "delete relaxation.",
          nb::call_guard<nb::gil_scoped_release>());
}

}  // namespace tyr::planning

#endif
