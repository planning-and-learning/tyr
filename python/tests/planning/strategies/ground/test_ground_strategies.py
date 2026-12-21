# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from python.tests.planning.support.ground import StateBuilderView, ground_task
from typing_extensions import override

from pytyr import planning


def test_pruning_strategy_subclasses_can_call_super_constructor() -> None:
    class PythonPruningStrategy(planning.ground.PruningStrategy):
        def __init__(self) -> None:
            super().__init__()

        @override
        def should_prune_state(self, state: StateBuilderView) -> bool:
            return False

        @override
        def should_prune_successor_state(
            self, succ_state: StateBuilderView, delta: planning.StateDelta, parent_is_start: bool, is_new: bool
        ) -> bool:
            return is_new

    pruning_strategy = PythonPruningStrategy()

    assert isinstance(pruning_strategy, planning.ground.PruningStrategy)


def test_goal_strategy_subclasses_can_call_super_constructor() -> None:
    task = ground_task()
    axiom_evaluator = planning.ground.AxiomEvaluator(task)
    state = planning.ground.StateRepository(task).initial_state(axiom_evaluator)

    class PythonGoalStrategy(planning.ground.GoalStrategy):
        def __init__(self) -> None:
            super().__init__()
            self.saw_state = False

        @override
        def is_static_goal_satisfied(self, task: planning.ground.Task) -> bool:
            return True

        @override
        def is_dynamic_goal_satisfied(self, seed_state: StateBuilderView, state: StateBuilderView) -> bool:
            self.saw_state = type(state) is planning.ground.StateBuilderView
            return False

    goal_strategy = PythonGoalStrategy()

    assert isinstance(goal_strategy, planning.ground.GoalStrategy)
    assert not planning.ground.GoalStrategy.is_dynamic_goal_satisfied(goal_strategy, state, state)
    assert goal_strategy.saw_state
