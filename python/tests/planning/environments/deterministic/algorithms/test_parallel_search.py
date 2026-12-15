# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import gc
from datetime import timedelta

import pytest
from python.tests.planning.support.components import (
    GroundNode,
    LiftedNode,
    algorithm_bindings,
    make_components_ground,
    make_components_lifted,
    make_gripper_tasks,
)
from pyyggdrasil.execution import ExecutionContext
from typing_extensions import override

from pytyr import formalism, planning

SearchResult = planning.lifted.deterministic.SearchResult | planning.ground.deterministic.SearchResult


def _assert_worker_statistics(result: SearchResult, num_workers: int) -> None:
    assert len(result.worker_statistics) == num_workers
    for getter in (
        "num_generated_successors",
        "num_expanded",
        "num_deadends",
        "num_pruned",
        "num_generated_candidates",
        "num_transferred_candidates",
        "num_registered_states",
        "state_storage_memory_usage",
    ):
        worker_total = sum(getattr(worker, getter)() for worker in result.worker_statistics)
        assert worker_total == getattr(result.statistics, getter)()
    assert result.statistics.communication_overhead() == (
        result.statistics.num_transferred_candidates() / result.statistics.num_generated_candidates()
        if result.statistics.num_generated_candidates()
        else 0
    )
    worker_idle_time = sum(
        (worker.idle_time() for worker in result.worker_statistics),
        start=timedelta(0),
    )
    assert abs(worker_idle_time - result.statistics.idle_time()) <= timedelta(microseconds=num_workers)
    assert sum(worker.num_destination_lock_acquisitions() for worker in result.worker_statistics) == (
        result.statistics.num_destination_lock_acquisitions()
    )
    worker_lock_wait_time = sum(
        (worker.destination_lock_wait_time() for worker in result.worker_statistics),
        start=timedelta(0),
    )
    assert abs(worker_lock_wait_time - result.statistics.destination_lock_wait_time()) <= timedelta(
        microseconds=num_workers
    )
    worker_lock_hold_time = sum(
        (worker.destination_lock_hold_time() for worker in result.worker_statistics),
        start=timedelta(0),
    )
    assert abs(worker_lock_hold_time - result.statistics.destination_lock_hold_time()) <= timedelta(
        microseconds=num_workers
    )


def _check_parallel_search_ground(task: planning.ground.Task) -> None:
    class EventHandler(planning.ground.deterministic.gbfs_lazy.EventHandler):
        def __init__(self) -> None:
            super().__init__()
            self.end_status: planning.SearchStatus | None = None
            self.num_expanded: int | None = None
            self.solved = False

        @override
        def on_start_search(self, node: GroundNode, h_value: float) -> None:
            pass

        @override
        def on_new_best_h_value(self, h_value: float) -> None:
            pass

        @override
        def on_end_search(self, status: planning.SearchStatus, statistics: planning.Statistics) -> None:
            self.end_status = status
            self.num_expanded = statistics.num_expanded()

        @override
        def on_solved(self, plan: planning.ground.deterministic.PlanBuilderView) -> None:
            self.solved = True

    state_repository, axiom_evaluator, successor_generator = make_components_ground(task)
    event_handler = EventHandler()
    options = planning.ground.deterministic.gbfs_lazy.Options()
    options.event_handler = event_handler
    options.num_search_workers = 2
    options.state_ownership = planning.StateOwnership.SHARED
    options.collect_destination_lock_statistics = True

    result = planning.ground.deterministic.gbfs_lazy.find_solution(
        planning.ground.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
        planning.ground.BlindHeuristic(),
        options,
    )

    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert result.goal_node is not None
    assert result.goal_node.state().context() == state_repository
    assert result.statistics.num_expanded() > 0
    assert result.statistics.num_destination_lock_acquisitions() > 0
    assert event_handler.end_status == result.status
    assert event_handler.num_expanded == result.statistics.num_expanded()
    assert event_handler.solved
    _assert_worker_statistics(result, 2)

    brfs_options = planning.ground.deterministic.brfs.Options()
    brfs_options.num_search_workers = 2
    brfs_result = planning.ground.deterministic.brfs.find_solution(
        planning.ground.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
        brfs_options,
    )
    assert brfs_result.status == planning.SearchStatus.SOLVED
    assert brfs_result.goal_node is not None
    assert brfs_result.goal_node.state().context() == state_repository
    _assert_worker_statistics(brfs_result, 2)

    astar_options = planning.ground.deterministic.astar_eager.Options()
    astar_options.num_search_workers = 2
    for mode in (planning.LayerSynchronization.BARRIER, planning.LayerSynchronization.NONE):
        astar_options.layer_synchronization = mode
        astar_result = planning.ground.deterministic.astar_eager.find_solution(
            planning.ground.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
            planning.ground.BlindHeuristic(),
            astar_options,
        )
        assert astar_result.status == planning.SearchStatus.SOLVED
        _assert_worker_statistics(astar_result, 2)


def _check_parallel_search_lifted(task: planning.lifted.Task) -> None:
    class EventHandler(planning.lifted.deterministic.gbfs_lazy.EventHandler):
        def __init__(self) -> None:
            super().__init__()
            self.end_status: planning.SearchStatus | None = None
            self.num_expanded: int | None = None
            self.solved = False

        @override
        def on_start_search(self, node: LiftedNode, h_value: float) -> None:
            pass

        @override
        def on_new_best_h_value(self, h_value: float) -> None:
            pass

        @override
        def on_end_search(self, status: planning.SearchStatus, statistics: planning.Statistics) -> None:
            self.end_status = status
            self.num_expanded = statistics.num_expanded()

        @override
        def on_solved(self, plan: planning.lifted.deterministic.PlanBuilderView) -> None:
            self.solved = True

    state_repository, axiom_evaluator, successor_generator = make_components_lifted(task)
    event_handler = EventHandler()
    options = planning.lifted.deterministic.gbfs_lazy.Options()
    options.event_handler = event_handler
    options.num_search_workers = 2
    options.state_ownership = planning.StateOwnership.SHARED
    options.collect_destination_lock_statistics = True

    result = planning.lifted.deterministic.gbfs_lazy.find_solution(
        planning.lifted.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
        planning.lifted.BlindHeuristic(),
        options,
    )

    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert result.goal_node is not None
    assert result.goal_node.state().context() == state_repository
    assert result.statistics.num_expanded() > 0
    assert result.statistics.num_destination_lock_acquisitions() > 0
    assert event_handler.end_status == result.status
    assert event_handler.num_expanded == result.statistics.num_expanded()
    assert event_handler.solved
    _assert_worker_statistics(result, 2)

    brfs_options = planning.lifted.deterministic.brfs.Options()
    brfs_options.num_search_workers = 2
    brfs_result = planning.lifted.deterministic.brfs.find_solution(
        planning.lifted.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
        brfs_options,
    )
    assert brfs_result.status == planning.SearchStatus.SOLVED
    assert brfs_result.goal_node is not None
    assert brfs_result.goal_node.state().context() == state_repository
    _assert_worker_statistics(brfs_result, 2)

    astar_options = planning.lifted.deterministic.astar_eager.Options()
    astar_options.num_search_workers = 2
    for mode in (planning.LayerSynchronization.BARRIER, planning.LayerSynchronization.NONE):
        astar_options.layer_synchronization = mode
        astar_result = planning.lifted.deterministic.astar_eager.find_solution(
            planning.lifted.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
            planning.lifted.BlindHeuristic(),
            astar_options,
        )
        assert astar_result.status == planning.SearchStatus.SOLVED
        _assert_worker_statistics(astar_result, 2)


def _check_null_python_heuristic_workers_ground(task: planning.ground.Task) -> None:
    class NullWorkerHeuristic(planning.ground.Heuristic):
        def __init__(self) -> None:
            super().__init__()

        @override
        def set_goal(self, goal: formalism.ConjunctiveConditionGround) -> None:
            pass

        @override
        def evaluate(self, state: planning.ground.StateBuilderView) -> float:
            return 0.0

        def make_worker(self, _execution_context: ExecutionContext) -> None:
            return None

    state_repository, axiom_evaluator, successor_generator = make_components_ground(task)
    options = planning.ground.deterministic.astar_eager.Options()
    options.num_search_workers = 2

    with pytest.raises(ValueError, match="heuristic does not support worker construction"):
        planning.ground.deterministic.astar_eager.find_solution(
            planning.ground.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
            NullWorkerHeuristic(),
            options,
        )


def _check_null_python_heuristic_workers_lifted(task: planning.lifted.Task) -> None:
    class NullWorkerHeuristic(planning.lifted.Heuristic):
        def __init__(self) -> None:
            super().__init__()

        @override
        def set_goal(self, goal: formalism.ConjunctiveConditionGround) -> None:
            pass

        @override
        def evaluate(self, state: planning.lifted.StateBuilderView) -> float:
            return 0.0

        def make_worker(self, _execution_context: ExecutionContext) -> None:
            return None

    state_repository, axiom_evaluator, successor_generator = make_components_lifted(task)
    options = planning.lifted.deterministic.astar_eager.Options()
    options.num_search_workers = 2

    with pytest.raises(ValueError, match="heuristic does not support worker construction"):
        planning.lifted.deterministic.astar_eager.find_solution(
            planning.lifted.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
            NullWorkerHeuristic(),
            options,
        )


def _check_python_goal_and_pruning_workers_ground(task: planning.ground.Task) -> None:
    state_repository, axiom_evaluator, successor_generator = make_components_ground(task)
    initial_state = state_repository.initial_state(axiom_evaluator)
    fluent_variables = [fact.variable() for fact in initial_state.fluent_facts()]
    factory_indices: dict[str, list[tuple[type[object], int]]] = {"goal": [], "pruning": []}
    worker_ids: dict[str, set[int]] = {"goal": set(), "pruning": set()}
    callback_indices: dict[str, list[int | None]] = {"goal": [], "pruning": []}
    # A state a callback keeps outlives the call only as its own copy (the search reuses the builder it is handed).
    retained_snapshots: list[tuple[planning.ground.StateBuilder, tuple[formalism.FDRValue, ...]]] = []

    class PythonGoalStrategy(planning.ground.GoalStrategy):
        def __init__(self, worker_index: int | None = None) -> None:
            super().__init__()
            self.worker_index = worker_index

        @override
        def make_worker(self, worker_index: planning.WorkerIndex) -> "PythonGoalStrategy":
            factory_indices["goal"].append((type(worker_index), int(worker_index)))
            worker = PythonGoalStrategy(int(worker_index))
            worker_ids["goal"].add(id(worker))
            return worker

        @override
        def is_static_goal_satisfied(self, task: planning.ground.Task) -> bool:
            callback_indices["goal"].append(self.worker_index)
            return True

        @override
        def is_dynamic_goal_satisfied(
            self,
            seed_state: planning.ground.StateBuilderView,
            state: planning.ground.StateBuilderView,
        ) -> bool:
            callback_indices["goal"].append(self.worker_index)
            if len(callback_indices["goal"]) > 2 and not retained_snapshots:
                kept = state_repository.state_builder()
                kept.assign(state)
                retained_snapshots.append((kept, tuple(state.get(variable) for variable in fluent_variables)))
            return False

    class PythonPruningStrategy(planning.ground.PruningStrategy):
        def __init__(self, worker_index: int | None = None) -> None:
            super().__init__()
            self.worker_index = worker_index

        @override
        def make_worker(self, worker_index: planning.WorkerIndex) -> "PythonPruningStrategy":
            factory_indices["pruning"].append((type(worker_index), int(worker_index)))
            worker = PythonPruningStrategy(int(worker_index))
            worker_ids["pruning"].add(id(worker))
            return worker

        @override
        def should_prune_state(self, state: planning.ground.StateBuilderView) -> bool:
            callback_indices["pruning"].append(self.worker_index)
            return False

        @override
        def should_prune_successor_state(
            self,
            state: planning.ground.StateBuilderView,
            succ_state: planning.ground.StateBuilderView,
            is_new_succ_state: bool,
        ) -> bool:
            callback_indices["pruning"].append(self.worker_index)
            return False

    options = planning.ground.deterministic.brfs.Options()
    options.num_search_workers = 2
    options.state_ownership = planning.StateOwnership.SHARED
    options.goal_strategy = PythonGoalStrategy()
    options.pruning_strategy = PythonPruningStrategy()

    result = planning.ground.deterministic.brfs.find_solution(
        planning.ground.deterministic.Environment(successor_generator, state_repository, axiom_evaluator), options
    )

    assert result.status == planning.SearchStatus.EXHAUSTED
    for strategy in ("goal", "pruning"):
        assert factory_indices[strategy] == [(planning.WorkerIndex, 1)]
        assert len(worker_ids[strategy]) == 1
        assert set(callback_indices[strategy]) == {None, 1}

    assert retained_snapshots
    snapshot, values = retained_snapshots[0]
    gc.collect()
    assert tuple(snapshot.view(state_repository).get(variable) for variable in fluent_variables) == values


def _check_python_goal_and_pruning_workers_lifted(task: planning.lifted.Task) -> None:
    state_repository, axiom_evaluator, successor_generator = make_components_lifted(task)
    initial_state = state_repository.initial_state(axiom_evaluator)
    fluent_variables = [fact.variable() for fact in initial_state.fluent_facts()]
    factory_indices: dict[str, list[tuple[type[object], int]]] = {"goal": [], "pruning": []}
    worker_ids: dict[str, set[int]] = {"goal": set(), "pruning": set()}
    callback_indices: dict[str, list[int | None]] = {"goal": [], "pruning": []}
    # A state a callback keeps outlives the call only as its own copy (the search reuses the builder it is handed).
    retained_snapshots: list[tuple[planning.lifted.StateBuilder, tuple[formalism.FDRValue, ...]]] = []

    class PythonGoalStrategy(planning.lifted.GoalStrategy):
        def __init__(self, worker_index: int | None = None) -> None:
            super().__init__()
            self.worker_index = worker_index

        @override
        def make_worker(self, worker_index: planning.WorkerIndex) -> "PythonGoalStrategy":
            factory_indices["goal"].append((type(worker_index), int(worker_index)))
            worker = PythonGoalStrategy(int(worker_index))
            worker_ids["goal"].add(id(worker))
            return worker

        @override
        def is_static_goal_satisfied(self, task: planning.lifted.Task) -> bool:
            callback_indices["goal"].append(self.worker_index)
            return True

        @override
        def is_dynamic_goal_satisfied(
            self,
            seed_state: planning.lifted.StateBuilderView,
            state: planning.lifted.StateBuilderView,
        ) -> bool:
            callback_indices["goal"].append(self.worker_index)
            if len(callback_indices["goal"]) > 2 and not retained_snapshots:
                kept = state_repository.state_builder()
                kept.assign(state)
                retained_snapshots.append((kept, tuple(state.get(variable) for variable in fluent_variables)))
            return False

    class PythonPruningStrategy(planning.lifted.PruningStrategy):
        def __init__(self, worker_index: int | None = None) -> None:
            super().__init__()
            self.worker_index = worker_index

        @override
        def make_worker(self, worker_index: planning.WorkerIndex) -> "PythonPruningStrategy":
            factory_indices["pruning"].append((type(worker_index), int(worker_index)))
            worker = PythonPruningStrategy(int(worker_index))
            worker_ids["pruning"].add(id(worker))
            return worker

        @override
        def should_prune_state(self, state: planning.lifted.StateBuilderView) -> bool:
            callback_indices["pruning"].append(self.worker_index)
            return False

        @override
        def should_prune_successor_state(
            self,
            state: planning.lifted.StateBuilderView,
            succ_state: planning.lifted.StateBuilderView,
            is_new_succ_state: bool,
        ) -> bool:
            callback_indices["pruning"].append(self.worker_index)
            return False

    options = planning.lifted.deterministic.brfs.Options()
    options.num_search_workers = 2
    options.state_ownership = planning.StateOwnership.SHARED
    options.goal_strategy = PythonGoalStrategy()
    options.pruning_strategy = PythonPruningStrategy()

    result = planning.lifted.deterministic.brfs.find_solution(
        planning.lifted.deterministic.Environment(successor_generator, state_repository, axiom_evaluator), options
    )

    assert result.status == planning.SearchStatus.EXHAUSTED
    for strategy in ("goal", "pruning"):
        assert factory_indices[strategy] == [(planning.WorkerIndex, 1)]
        assert len(worker_ids[strategy]) == 1
        assert set(callback_indices[strategy]) == {None, 1}

    assert retained_snapshots
    snapshot, values = retained_snapshots[0]
    gc.collect()
    assert tuple(snapshot.view(state_repository).get(variable) for variable in fluent_variables) == values


def _check_missing_or_null_python_strategy_workers_ground(task: planning.ground.Task) -> None:
    class MissingWorkerGoalStrategy(planning.ground.GoalStrategy):
        # It returns None to test the rejection of a missing worker; the stubs promise a GoalStrategy.
        @override
        def make_worker(self, worker_index: planning.WorkerIndex) -> None:  # pyright: ignore[reportIncompatibleMethodOverride]
            return None

        @override
        def is_static_goal_satisfied(self, task: planning.ground.Task) -> bool:
            return True

        @override
        def is_dynamic_goal_satisfied(
            self,
            seed_state: planning.ground.StateBuilderView,
            state: planning.ground.StateBuilderView,
        ) -> bool:
            return False

    class MissingWorkerPruningStrategy(planning.ground.PruningStrategy):
        # It returns None to test the rejection of a missing worker; the stubs promise a PruningStrategy.
        @override
        def make_worker(self, worker_index: planning.WorkerIndex) -> None:  # pyright: ignore[reportIncompatibleMethodOverride]
            return None

    state_repository, axiom_evaluator, successor_generator = make_components_ground(task)
    cases = (
        ("goal_strategy", MissingWorkerGoalStrategy(), "goal strategy does not support worker construction"),
        (
            "pruning_strategy",
            MissingWorkerPruningStrategy(),
            "pruning strategy does not support worker construction",
        ),
    )

    for field, strategy, error in cases:
        options = planning.ground.deterministic.brfs.Options()
        options.num_search_workers = 2
        setattr(options, field, strategy)
        with pytest.raises(ValueError, match=error):
            planning.ground.deterministic.brfs.find_solution(
                planning.ground.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
                options,
            )


def _check_missing_or_null_python_strategy_workers_lifted(task: planning.lifted.Task) -> None:
    class MissingWorkerGoalStrategy(planning.lifted.GoalStrategy):
        # It returns None to test the rejection of a missing worker; the stubs promise a GoalStrategy.
        @override
        def make_worker(self, worker_index: planning.WorkerIndex) -> None:  # pyright: ignore[reportIncompatibleMethodOverride]
            return None

        @override
        def is_static_goal_satisfied(self, task: planning.lifted.Task) -> bool:
            return True

        @override
        def is_dynamic_goal_satisfied(
            self,
            seed_state: planning.lifted.StateBuilderView,
            state: planning.lifted.StateBuilderView,
        ) -> bool:
            return False

    class MissingWorkerPruningStrategy(planning.lifted.PruningStrategy):
        # It returns None to test the rejection of a missing worker; the stubs promise a PruningStrategy.
        @override
        def make_worker(self, worker_index: planning.WorkerIndex) -> None:  # pyright: ignore[reportIncompatibleMethodOverride]
            return None

    state_repository, axiom_evaluator, successor_generator = make_components_lifted(task)
    cases = (
        ("goal_strategy", MissingWorkerGoalStrategy(), "goal strategy does not support worker construction"),
        (
            "pruning_strategy",
            MissingWorkerPruningStrategy(),
            "pruning strategy does not support worker construction",
        ),
    )

    for field, strategy, error in cases:
        options = planning.lifted.deterministic.brfs.Options()
        options.num_search_workers = 2
        setattr(options, field, strategy)
        with pytest.raises(ValueError, match=error):
            planning.lifted.deterministic.brfs.find_solution(
                planning.lifted.deterministic.Environment(successor_generator, state_repository, axiom_evaluator),
                options,
            )


def test_parallel_search_is_available_through_python_bindings() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_parallel_search_ground(ground_task)
    _check_parallel_search_lifted(lifted_task)


def test_parallel_search_rejects_null_python_heuristic_workers() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_null_python_heuristic_workers_ground(ground_task)
    _check_null_python_heuristic_workers_lifted(lifted_task)


def test_parallel_search_constructs_python_goal_and_pruning_workers() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_python_goal_and_pruning_workers_ground(ground_task)
    _check_python_goal_and_pruning_workers_lifted(lifted_task)


def test_parallel_search_rejects_missing_or_null_python_strategy_workers() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_missing_or_null_python_strategy_workers_ground(ground_task)
    _check_missing_or_null_python_strategy_workers_lifted(lifted_task)


def test_parallel_astar_layer_synchronization_is_bound() -> None:
    assert planning.LayerSynchronization.BARRIER != planning.LayerSynchronization.NONE

    for task_module in (planning.ground, planning.lifted):
        options = algorithm_bindings(task_module, "astar_eager").Options()
        assert options.layer_synchronization == planning.LayerSynchronization.BARRIER
        options.layer_synchronization = planning.LayerSynchronization.NONE
        assert options.layer_synchronization == planning.LayerSynchronization.NONE


def test_state_ownership_is_bound() -> None:
    assert planning.StateOwnership.SHARED != planning.StateOwnership.DISTRIBUTED

    for task_module in (planning.ground, planning.lifted):
        for algorithm_module in (
            algorithm_bindings(task_module, "astar_eager"),
            algorithm_bindings(task_module, "brfs"),
            algorithm_bindings(task_module, "gbfs_lazy"),
        ):
            options = algorithm_module.Options()
            assert options.state_ownership == planning.StateOwnership.DISTRIBUTED
            options.state_ownership = planning.StateOwnership.SHARED
            assert options.state_ownership == planning.StateOwnership.SHARED


def test_dist_hash_mode_is_bound() -> None:
    assert planning.DistHashMode.RANDOM != planning.DistHashMode.LMCUT

    for task_module in (planning.ground, planning.lifted):
        for algorithm_module in (
            algorithm_bindings(task_module, "astar_eager"),
            algorithm_bindings(task_module, "brfs"),
            algorithm_bindings(task_module, "gbfs_lazy"),
        ):
            options = algorithm_module.Options()
            assert options.dist_hash_mode == planning.DistHashMode.RANDOM
            options.dist_hash_mode = planning.DistHashMode.LMCUT
            assert options.dist_hash_mode == planning.DistHashMode.LMCUT
