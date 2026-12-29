# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from python.tests.planning.support.lifted import ExtendedStateBuilderView, UnextendedStateBuilderView, lifted_task
from typing_extensions import override

from pytyr import planning


def test_pruning_strategy_subclasses_can_call_super_constructor() -> None:
    class PythonPruningStrategy(planning.lifted.PruningStrategy):
        def __init__(self) -> None:
            super().__init__()

        @override
        def should_prune_state(self, state: UnextendedStateBuilderView) -> bool:
            return False

        @override
        def should_prune_successor_state(
            self,
            succ_state: UnextendedStateBuilderView,
            delta: planning.StateDelta,
            parent_is_start: bool,
            is_new: bool,
        ) -> bool:
            return is_new

    pruning_strategy = PythonPruningStrategy()

    assert isinstance(pruning_strategy, planning.lifted.PruningStrategy)


def test_goal_strategy_subclasses_can_call_super_constructor() -> None:
    task = lifted_task()
    axiom_evaluator = planning.lifted.AxiomEvaluator(task)
    state = axiom_evaluator.extend(planning.lifted.StateRepository(task).initial_state())

    class PythonGoalStrategy(planning.lifted.GoalStrategy):
        def __init__(self) -> None:
            super().__init__()
            self.saw_state = False

        @override
        def is_static_goal_satisfied(self, task: planning.lifted.Task) -> bool:
            return True

        @override
        def is_dynamic_goal_satisfied(
            self, seed_state: ExtendedStateBuilderView, state: ExtendedStateBuilderView
        ) -> bool:
            self.saw_state = type(state) is planning.lifted.ExtendedStateBuilderView
            return False

    goal_strategy = PythonGoalStrategy()

    assert isinstance(goal_strategy, planning.lifted.GoalStrategy)
    assert not planning.lifted.GoalStrategy.is_dynamic_goal_satisfied(goal_strategy, state, state)
    assert goal_strategy.saw_state
