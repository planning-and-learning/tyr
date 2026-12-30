# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from python.tests.planning.support.ground import ground_task
from python.tests.planning.support.lifted import lifted_task

from pytyr import planning


def _names(graph: planning.FactLandmarkGraph | None) -> dict[str, set[str]]:
    assert graph is not None
    return {
        str(graph.vertex_value(v)): {str(graph.vertex_value(u)) for u in graph.in_neighbours(v)}
        for v in graph.vertices()
    }


def test_fact_landmarks_of_the_ground_and_the_lifted_task_agree() -> None:
    lifted = lifted_task()
    lifted_state = planning.lifted.StateRepository(lifted).initial_state(planning.lifted.AxiomEvaluator(lifted))
    lifted_landmarks = _names(planning.lifted.compute_fact_landmarks(planning.lifted.RPGProgram(lifted), lifted_state))

    ground = ground_task()
    ground_state = planning.ground.StateRepository(ground).initial_state(planning.ground.AxiomEvaluator(ground))
    ground_landmarks = _names(planning.ground.compute_fact_landmarks(planning.ground.RPGProgram(ground), ground_state))

    assert lifted_landmarks == ground_landmarks
    goals = {str(fact.atom()) for fact in lifted.task().goal().positive_facts().elements()}
    assert goals <= lifted_landmarks.keys()


def test_landmark_count_guides_a_search() -> None:
    task = lifted_task()
    heuristic = planning.lifted.LandmarkCountHeuristic(task)
    assert heuristic.task() is task
    result = planning.lifted.deterministic.gbfs_lazy.find_solution(
        planning.lifted.deterministic.Environment(task), heuristic
    )
    assert result.status == planning.SearchStatus.SOLVED
