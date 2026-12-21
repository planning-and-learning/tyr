# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Hash-distributed A* across MPI processes, each with threads of its own.

Every process runs this whole script: it parses and builds the task itself, and the processes exchange only states.
Start it with as many processes as num_distributed_search_workers says (pyurd-native ships MPICH's mpiexec):

    GRIPPER=$(python3 -c "import pypddl_datasets; print(pypddl_datasets.fetch_domain('classical/tests/gripper').path)")
    MPIEXEC=$(python3 -c "import pyurd_native; print(pyurd_native.native_prefix() / 'bin/mpiexec')")
    $MPIEXEC -n 2 python3 python/examples/planning/distributed.py -D "$GRIPPER/domain.pddl" -P "$GRIPPER/test-1.pddl" \
        --num-distributed-search-workers 2 --num-shared-search-workers 2

Author: Dominik Drexler (dominik.drexler@liu.se)
"""

import argparse
from pathlib import Path

from pypddl.formalism import ParserOptions

from pytyr.formalism import Parser
from pytyr.planning import distributed_rank
from pytyr.planning.lifted import AxiomEvaluator, MaxRPGHeuristic, StateRepository, SuccessorGenerator, Task
from pytyr.planning.lifted.deterministic import Environment
from pytyr.planning.lifted.deterministic.astar_eager import Options, find_solution


def main() -> None:
    """Run hash-distributed A* with h^max over all MPI processes; the first process prints the plan."""
    arg_parser = argparse.ArgumentParser(description="Hash-distributed A* over MPI processes.")
    # The executables' arguments.
    arg_parser.add_argument(
        "-D", "--domain-filepath", type=Path, required=True, help="The path to the PDDL domain file."
    )
    arg_parser.add_argument(
        "-P", "--problem-filepath", type=Path, required=True, help="The path to the PDDL problem file."
    )
    arg_parser.add_argument(
        "-M", "--num-shared-search-workers", type=int, default=1, help="The number of search threads in each process."
    )
    arg_parser.add_argument(
        "--num-distributed-search-workers",
        type=int,
        default=1,
        help="The number of processes (start them with mpiexec -n <the same number>).",
    )
    args = arg_parser.parse_args()

    parser_options = ParserOptions()
    parser = Parser(str(args.domain_filepath), parser_options)
    task = Task(parser.parse_task(str(args.problem_filepath), parser_options))
    environment = Environment(SuccessorGenerator(task), StateRepository(task), AxiomEvaluator(task))

    options = Options()
    options.num_shared_search_workers = args.num_shared_search_workers
    options.num_distributed_search_workers = args.num_distributed_search_workers
    # Every process takes part and returns the same result.
    search_result = find_solution(environment, MaxRPGHeuristic(task), options)

    if distributed_rank() == 0:
        print("Search status:", search_result.status)
        plan = search_result.plan
        if plan is not None:
            print(f"Found plan with length {plan.length()} and cost {plan.cost()}")
            print(plan)


if __name__ == "__main__":
    main()
