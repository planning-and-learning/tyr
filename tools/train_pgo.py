# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only
"""Run the searches whose profile a TYR_PGO=USE build optimizes for, with a pytyr built with TYR_PGO=GENERATE.

Each task runs with lazy GBFS and FF and with A* and hmax, lifted and ground, in a process of its own: a profile is
written when its process ends. Time bounds the searches, not states, so that each has about the same weight in the
profile: some tasks expand a hundred times as many states per second as others.
"""

import argparse
import multiprocessing
import os
from datetime import timedelta

from pypddl.formalism import ParserOptions
from pypddl_datasets import Task, fetch_task

from pytyr.formalism import Parser
from pytyr.planning import SearchBudget, ground, lifted

# One task of each domain; together they use every PDDL requirement tyr searches with. The hard-to-ground domains are
# left out: they measure the result.
TASKS = (
    "classical/downward-benchmarks/barman-sat14-strips/p4-11-5-15.pddl",
    "classical/downward-benchmarks/cavediving-14-adl/testing04_easy.pddl",
    "classical/downward-benchmarks/data-network-sat18-strips/p07.pddl",
    "classical/downward-benchmarks/floortile-sat11-strips/seq-p06-011.pddl",
    "classical/downward-benchmarks/hiking-sat14-strips/ptesting-2-4-7.pddl",
    "classical/downward-benchmarks/miconic-fulladl/f16-3.pddl",
    "classical/downward-benchmarks/openstacks-sat08-adl/p18.pddl",
    "classical/downward-benchmarks/pathways/p18.pddl",
    "classical/downward-benchmarks/philosophers/p25-phil26.pddl",
    "classical/downward-benchmarks/psr-middle/p20-s69-n5-l3-f30.pddl",
    "classical/downward-benchmarks/recharging-robots-sat23-adl/p12.pddl",
    "classical/downward-benchmarks/rubiks-cube-sat23-adl/p11.pddl",
    "classical/downward-benchmarks/schedule/probschedule-27-1.pddl",
    "classical/downward-benchmarks/termes-sat18-strips/p16.pddl",
    "numeric/ipc2023/farmland/pfile11.pddl",
    "numeric/ipc2023/fo-sailing/pfile11.pddl",
    "numeric/ipc2023/markettrader/pfile11.pddl",
    "numeric/ipc2026/sailing-wind-sat/problem_18.pddl",
    "temporal/ipc2002/rovers-time-automatic/instance-15.pddl",
    "temporal/ipc2002/zenotravel-time-automatic/instance-11.pddl",
    "temporal/ipc2004/airport-temporal-time-windows-adl/instance-15.pddl",
    "temporal/ipc2004/umts-temporal-time-windows-strips/instance-30.pddl",
    "temporal/ipc2006/openstacks-time/instance-11.pddl",
    "temporal/ipc2011/floor-tile-temporal-satisficing/instance-11.pddl",
)


def search_lifted(task: lifted.Task, budget: SearchBudget) -> None:
    """Run the searches on a lifted task."""

    def environment() -> lifted.deterministic.Environment:
        return lifted.deterministic.Environment(
            lifted.SuccessorGenerator(task), lifted.StateRepository(task), lifted.AxiomEvaluator(task)
        )

    gbfs_options = lifted.deterministic.gbfs_lazy.Options()
    gbfs_options.search_budget = budget
    lifted.deterministic.gbfs_lazy.find_solution(environment(), lifted.FFRPGHeuristic(task), gbfs_options)

    astar_options = lifted.deterministic.astar_eager.Options()
    astar_options.search_budget = budget
    lifted.deterministic.astar_eager.find_solution(environment(), lifted.MaxRPGHeuristic(task), astar_options)


def search_ground(task: ground.Task, budget: SearchBudget) -> None:
    """Run the searches on a ground task."""

    def environment() -> ground.deterministic.Environment:
        return ground.deterministic.Environment(
            ground.SuccessorGenerator(task), ground.StateRepository(task), ground.AxiomEvaluator(task)
        )

    gbfs_options = ground.deterministic.gbfs_lazy.Options()
    gbfs_options.search_budget = budget
    ground.deterministic.gbfs_lazy.find_solution(environment(), ground.FFRPGHeuristic(task), gbfs_options)

    astar_options = ground.deterministic.astar_eager.Options()
    astar_options.search_budget = budget
    ground.deterministic.astar_eager.find_solution(environment(), ground.MaxRPGHeuristic(task), astar_options)


def train(files: Task, max_time: timedelta) -> None:
    """Run the searches on one task, lifted and ground."""
    options = ParserOptions()
    task = lifted.Task(Parser(files.domain_path, options).parse_task(files.task_path, options))
    budget = SearchBudget(max_time=max_time)
    search_lifted(task, budget)
    search_ground(task.instantiate_ground_task(lifted.GroundTaskInstantiationOptions()).task, budget)
    print(files.domain, files.problem, flush=True)


def main() -> None:
    """Run all searches."""
    arg_parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    arg_parser.add_argument("--max-time", type=float, default=2, help="The seconds of each search.")
    arg_parser.add_argument("-j", "--jobs", type=int, default=os.cpu_count(), help="The number of parallel searches.")
    args = arg_parser.parse_args()

    runs = [(fetch_task(name), timedelta(seconds=args.max_time)) for name in TASKS]
    with multiprocessing.get_context("spawn").Pool(args.jobs, maxtasksperchild=1) as pool:
        pool.starmap(train, runs, chunksize=1)


if __name__ == "__main__":
    main()
