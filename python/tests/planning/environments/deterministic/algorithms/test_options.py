# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import signal
import threading
import time
from datetime import timedelta

import pytest
from python.tests.planning.support.components import GRIPPER, algorithm_bindings, make_gripper_tasks
from typing_extensions import override

from pytyr import planning
from pytyr.formalism import Parser

ALGORITHMS = ("astar_eager", "gbfs_lazy", "brfs", "iw", "siw")


def test_options_are_keywords_with_the_defaults_of_the_attributes() -> None:
    for task_module in (planning.ground, planning.lifted):
        for name in ALGORITHMS:
            algorithm = algorithm_bindings(task_module, name)
            assert repr(algorithm.Options()) == repr(algorithm.Options(start_node=None, event_handler=None))
            with pytest.raises(TypeError):
                algorithm.Options(no_such_option=1)

    options = planning.lifted.deterministic.gbfs_lazy.Options(
        random_seed=3,
        cost_mode=planning.CostMode.UNIT,
        search_budget=planning.SearchBudget(max_num_states=7, max_time=timedelta(seconds=5)),
    )
    assert options.random_seed == 3
    assert options.cost_mode == planning.CostMode.UNIT
    assert options.search_budget.max_num_states == 7
    assert options.search_budget.max_time == timedelta(seconds=5)
    assert options.use_preferred_actions
    assert "random_seed=3" in repr(options)
    assert "max_num_states=7" in repr(options)


def test_options_keep_the_start_nodes_repository_alive() -> None:
    _, task = make_gripper_tasks()

    def options() -> planning.lifted.deterministic.brfs.Options:
        repository = planning.lifted.StateRepository(task)
        node = repository.initial_node()
        return planning.lifted.deterministic.brfs.Options(start_node=node)

    environment = planning.lifted.deterministic.Environment(task)
    result = planning.lifted.deterministic.brfs.find_solution(environment, options())
    assert result.status == planning.SearchStatus.SOLVED


def test_searches_take_a_task_and_defaults() -> None:
    task = planning.lifted.Task(Parser(GRIPPER.domain_path).parse_task(GRIPPER.task_path))
    result = planning.lifted.deterministic.gbfs_lazy.find_solution(
        planning.lifted.deterministic.Environment(task), planning.lifted.FFRPGHeuristic(task, split_rules=False)
    )
    assert result.plan is not None
    assert (
        repr(result) == f"SearchResult(status=SOLVED, plan_length={len(result.plan)}, plan_cost={result.plan.cost():g})"
    )
    assert repr(planning.lifted.deterministic.SearchResult()) == "SearchResult(status=IN_PROGRESS)"


def test_search_refuses_the_heuristic_of_another_task() -> None:
    _, task = make_gripper_tasks()
    _, other_task = make_gripper_tasks()
    environment = planning.lifted.deterministic.Environment(task)
    for heuristic in (planning.lifted.FFRPGHeuristic(other_task), planning.lifted.GoalCountHeuristic(other_task)):
        assert heuristic.task() is other_task
        with pytest.raises(ValueError, match="different task"):
            planning.lifted.deterministic.gbfs_lazy.find_solution(environment, heuristic)
    assert planning.lifted.BlindHeuristic().task() is None


class NoPlanLeft(planning.lifted.GoalStrategy):
    """A goal no state reaches, without derived atoms: counts the tests of extended states and of others."""

    def __init__(self) -> None:
        super().__init__()
        self.num_extended = 0
        self.num_unextended = 0

    @override
    def is_static_goal_satisfied(self, task: planning.lifted.Task) -> bool:
        return True

    @override
    def is_dynamic_goal_satisfied(
        self, seed_state: planning.lifted.ExtendedStateBuilderView, state: planning.lifted.ExtendedStateBuilderView
    ) -> bool:
        self.num_extended += 1
        return False

    @override
    def reads_derived_atoms(self) -> bool:
        return False

    @override
    def is_unextended_goal_satisfied(
        self, seed_state: planning.lifted.UnextendedStateBuilderView, state: planning.lifted.UnextendedStateBuilderView
    ) -> bool:
        self.num_unextended += 1
        return False


def test_a_goal_without_derived_atoms_is_tested_on_unextended_states() -> None:
    _, task = make_gripper_tasks()
    environment = planning.lifted.deterministic.Environment(task)
    brfs = planning.lifted.deterministic.brfs

    goal = NoPlanLeft()
    result = brfs.find_solution(environment, brfs.Options(goal_strategy=goal))
    assert result.status == planning.SearchStatus.EXHAUSTED
    assert goal.num_extended == 1  # the start state
    assert goal.num_unextended > 0

    assert planning.lifted.ConjunctiveGoalStrategy(environment.axiom_evaluator()).reads_derived_atoms() is False


@pytest.mark.parametrize("num_workers", [1, 2])
def test_ctrl_c_ends_a_search(num_workers: int) -> None:
    _, task = make_gripper_tasks()

    class NeverGoal(planning.lifted.GoalStrategy):
        @override
        def make_worker(self, worker_index: planning.WorkerIndex) -> "NeverGoal":
            return NeverGoal()

        @override
        def is_static_goal_satisfied(self, task: planning.lifted.Task) -> bool:
            return True

        @override
        def is_dynamic_goal_satisfied(
            self, seed_state: planning.lifted.ExtendedStateBuilderView, state: planning.lifted.ExtendedStateBuilderView
        ) -> bool:
            time.sleep(0.05)
            return False

    options = planning.lifted.deterministic.brfs.Options(
        goal_strategy=NeverGoal(), num_shared_search_workers=num_workers
    )
    # Python's own handler: a process started in the background ignores the signal.
    previous_handler = signal.signal(signal.SIGINT, signal.default_int_handler)
    timer = threading.Timer(0.3, signal.raise_signal, [signal.SIGINT])
    timer.start()
    try:
        with pytest.raises(KeyboardInterrupt):
            planning.lifted.deterministic.brfs.find_solution(planning.lifted.deterministic.Environment(task), options)
    finally:
        timer.join()
        signal.signal(signal.SIGINT, previous_handler)
