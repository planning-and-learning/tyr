# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""IW and SIW over MPI processes: the test runs this file under mpiexec, each process with its own novelty table."""

import subprocess
import sys

import pyurd_native
from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task

from pytyr import planning
from pytyr.formalism import Parser

TRANSPORT = fetch_task("classical/tests/transport/test-1.pddl")
NUM_PROCESSES = 2
MAX_ARITY = 2


def _search() -> None:
    options = ParserOptions()
    parser = Parser(str(TRANSPORT.domain_path), options)
    lifted_task = planning.lifted.Task(parser.parse_task(str(TRANSPORT.task_path), options))
    ground_task = lifted_task.instantiate_ground_task(planning.lifted.GroundTaskInstantiationOptions()).task

    lifted = planning.lifted
    lifted_brfs = lifted.deterministic.brfs.Solver(
        lifted.deterministic.Environment(
            lifted.SuccessorGenerator(lifted_task),
            lifted.StateRepository(lifted_task),
            lifted.AxiomEvaluator(lifted_task),
        )
    )
    lifted_brfs.options.num_distributed_search_workers = NUM_PROCESSES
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


def test_iw_and_siw_solve_over_processes() -> None:
    mpiexec = pyurd_native.native_prefix() / "bin/mpiexec"
    result = subprocess.run(
        [str(mpiexec), "-n", str(NUM_PROCESSES), sys.executable, __file__],
        capture_output=True,
        text=True,
        timeout=120,
        check=False,
    )
    assert result.returncode == 0, result.stdout + result.stderr


if __name__ == "__main__":
    _search()
