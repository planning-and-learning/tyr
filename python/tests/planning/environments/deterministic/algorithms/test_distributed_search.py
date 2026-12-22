# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Searches over MPI processes: each test runs a check of this file under mpiexec."""

import subprocess
import sys
from datetime import timedelta
from pathlib import Path

import pytest
import pyurd_native
from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task

from pytyr import planning
from pytyr.formalism import Parser

TRANSPORT = fetch_task("classical/tests/transport/test-1.pddl")
NUM_PROCESSES = 2
NUMERIC = fetch_task("numeric/tests/counters/test-1.pddl")
MAX_ARITY = 2
GRIPPER = fetch_task("classical/downward-benchmarks/gripper/prob04.pddl")
GRIPPER_PLAN_LENGTH = 29
NUM_REPETITIONS = 5


def _lifted_brfs(domain_path: Path, task_path: Path) -> planning.lifted.deterministic.brfs.Solver:
    options = ParserOptions()
    task = planning.lifted.Task(Parser(str(domain_path), options).parse_task(str(task_path), options))
    solver = planning.lifted.deterministic.brfs.Solver(
        planning.lifted.deterministic.Environment(
            planning.lifted.SuccessorGenerator(task),
            planning.lifted.StateRepository(task),
            planning.lifted.AxiomEvaluator(task),
        )
    )
    solver.options.num_distributed_search_workers = NUM_PROCESSES
    return solver


def _time_limit() -> None:
    """IW and SIW leave together, wherever their time runs out."""
    algorithms = planning.lifted.deterministic
    finished = (planning.SearchStatus.OUT_OF_TIME, planning.SearchStatus.SOLVED)
    for milliseconds in (0, 1, 2, 3, 5, 8, 13, 20, 30, 50):
        brfs = _lifted_brfs(TRANSPORT.domain_path, TRANSPORT.task_path)
        brfs.options.search_budget.max_time = timedelta(milliseconds=milliseconds)
        assert algorithms.iw.find_solution(brfs, MAX_ARITY, algorithms.iw.Options()).status in finished
        iw = algorithms.iw.Solver(brfs, MAX_ARITY)
        assert algorithms.siw.find_solution(iw, algorithms.siw.Options()).status in finished


def _layers() -> None:
    """Deliveries arrive while a process finds its layer finished: a larger task, over more processes."""
    options = ParserOptions()
    lifted_task = planning.lifted.Task(
        Parser(str(GRIPPER.domain_path), options).parse_task(str(GRIPPER.task_path), options)
    )
    task = lifted_task.instantiate_ground_task(planning.lifted.GroundTaskInstantiationOptions()).task
    ground = planning.ground
    solver = ground.deterministic.brfs.Solver(
        ground.deterministic.Environment(
            ground.SuccessorGenerator(task), ground.StateRepository(task), ground.AxiomEvaluator(task)
        )
    )
    solver.options.num_distributed_search_workers = planning.distributed_size()
    for _ in range(NUM_REPETITIONS):
        result = solver.solve()
        assert result.status == planning.SearchStatus.SOLVED
        assert result.plan is not None
        assert result.plan.length() == GRIPPER_PLAN_LENGTH


def _lifted_numeric_fluents() -> None:
    brfs = _lifted_brfs(NUMERIC.domain_path, NUMERIC.task_path)
    with pytest.raises(ValueError, match="numeric fluents"):
        brfs.solve()


def _iw_and_siw() -> None:
    options = ParserOptions()
    parser = Parser(str(TRANSPORT.domain_path), options)
    lifted_task = planning.lifted.Task(parser.parse_task(str(TRANSPORT.task_path), options))
    ground_task = lifted_task.instantiate_ground_task(planning.lifted.GroundTaskInstantiationOptions()).task

    lifted = planning.lifted
    lifted_brfs = _lifted_brfs(TRANSPORT.domain_path, TRANSPORT.task_path)
    lifted_results = (
        lifted.deterministic.iw.find_solution(lifted_brfs, MAX_ARITY, lifted.deterministic.iw.Options()),
        lifted.deterministic.siw.find_solution(
            lifted.deterministic.iw.Solver(lifted_brfs, MAX_ARITY), lifted.deterministic.siw.Options()
        ),
    )

    ground = planning.ground
    ground_brfs = ground.deterministic.brfs.Solver(
        ground.deterministic.Environment(
            ground.SuccessorGenerator(ground_task),
            ground.StateRepository(ground_task),
            ground.AxiomEvaluator(ground_task),
        )
    )
    ground_brfs.options.num_distributed_search_workers = NUM_PROCESSES
    ground_results = (
        ground.deterministic.iw.find_solution(ground_brfs, MAX_ARITY, ground.deterministic.iw.Options()),
        ground.deterministic.siw.find_solution(
            ground.deterministic.iw.Solver(ground_brfs, MAX_ARITY), ground.deterministic.siw.Options()
        ),
    )

    for result in lifted_results:
        assert result.status == planning.SearchStatus.SOLVED
        assert result.plan is not None
    for result in ground_results:
        assert result.status == planning.SearchStatus.SOLVED
        assert result.plan is not None


CHECKS = {check.__name__: check for check in (_iw_and_siw, _time_limit, _layers, _lifted_numeric_fluents)}
CHECK_PROCESSES = {"_layers": 4}


@pytest.mark.parametrize("check", CHECKS)
def test_over_processes(check: str) -> None:
    mpiexec = pyurd_native.native_prefix() / "bin/mpiexec"
    result = subprocess.run(
        [str(mpiexec), "-n", str(CHECK_PROCESSES.get(check, NUM_PROCESSES)), sys.executable, __file__, check],
        capture_output=True,
        text=True,
        timeout=120,
        check=False,
    )
    assert result.returncode == 0, result.stdout + result.stderr


if __name__ == "__main__":
    CHECKS[sys.argv[1]]()
