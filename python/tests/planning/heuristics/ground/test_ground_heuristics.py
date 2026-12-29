# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from python.tests.planning.support.ground import ExtendedStateBuilderView, ground_task
from typing_extensions import override

from pytyr import formalism, planning


def test_heuristic_subclasses_dispatch_virtual_methods_through_base_binding() -> None:
    task = ground_task()
    axiom_evaluator = planning.ground.AxiomEvaluator(task)
    state_repository = planning.ground.StateRepository(task)
    state = axiom_evaluator.extend(state_repository.initial_state())
    goal = task.task().goal()

    class PythonHeuristic(planning.ground.Heuristic):
        def __init__(self) -> None:
            super().__init__()
            self.goal: formalism.ConjunctiveConditionGround | None = None
            self.saw_state = False

        @override
        def set_goal(self, goal: formalism.ConjunctiveConditionGround) -> None:
            self.goal = goal

        @override
        def evaluate(self, state: ExtendedStateBuilderView) -> float:
            self.saw_state = type(state) is planning.ground.ExtendedStateBuilderView
            return 7.0

    heuristic = PythonHeuristic()

    assert isinstance(heuristic, planning.ground.Heuristic)

    planning.ground.Heuristic.set_goal(heuristic, goal)
    value = planning.ground.Heuristic.evaluate(heuristic, state)

    assert heuristic.goal == goal
    assert value == 7.0
    assert heuristic.saw_state
