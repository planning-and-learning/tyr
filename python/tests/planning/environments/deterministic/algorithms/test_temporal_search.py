# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pathlib import Path

import pytest
from pypddl.formalism import ParserOptions

from pytyr import planning
from pytyr.formalism import Parser
from pytyr.planning import lifted

TASKS = Path(__file__).resolve().parents[6] / "tests/support/data/planning/tasks"


def _task() -> lifted.Task:
    options = ParserOptions()
    parser = Parser(str(TASKS / "work/domain.pddl"), options)
    return lifted.Task(parser.parse_task(str(TASKS / "work/work-2.pddl"), options))


def _environment() -> lifted.deterministic.Environment:
    task = _task()
    return lifted.deterministic.Environment(
        lifted.SuccessorGenerator(task), lifted.StateRepository(task), lifted.AxiomEvaluator(task)
    )


def _replays(environment: lifted.deterministic.Environment, plan: lifted.deterministic.OwnedPlanBuilderView) -> bool:
    """Whether each label of the plan can happen in the state its step starts from, reaching the step's state."""
    node = plan.start_node()
    for step in plan.successors():
        successor = environment.successor(node, step.label())
        assert successor is not None
        environment.state_repository().find(successor)
        environment.axiom_evaluator().extend(successor, environment.state_repository())
        if not environment.successor_generator().applicable(successor, environment.state_repository()):
            return False
        reached = environment.state_repository().insert(successor).node()
        if reached.state().unpack().pack() != step.node().state().unpack().pack():
            return False
        node = reached
    return True


def test_searches_solve_a_temporal_task_with_plans_that_replay() -> None:
    """A* (cost the makespan under total-time), BrFS and GBFS solve a temporal task; their plans replay."""
    environment = _environment()

    astar = lifted.deterministic.astar_eager.find_solution(
        environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
    )
    brfs = lifted.deterministic.brfs.find_solution(environment, lifted.deterministic.brfs.Options())
    gbfs = lifted.deterministic.gbfs_lazy.find_solution(
        environment, lifted.BlindHeuristic(), lifted.deterministic.gbfs_lazy.Options()
    )
    for result in (astar, brfs, gbfs):
        assert result.status == planning.SearchStatus.SOLVED
        assert result.plan is not None
        assert _replays(environment, result.plan)
    assert astar.plan is not None
    assert astar.plan.cost() == astar.plan.goal_node().metric() == 2


def test_parallel_lazy_gbfs_solves_a_temporal_task() -> None:
    """A parallel lazy GBFS finds a plan of a temporal task that replays."""
    environment = _environment()
    options = lifted.deterministic.gbfs_lazy.Options()
    options.num_shared_search_workers = 2
    result = lifted.deterministic.gbfs_lazy.find_solution(environment, lifted.BlindHeuristic(), options)
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert _replays(environment, result.plan)


def test_searches_that_do_not_take_a_temporal_task_reject_it() -> None:
    """IW and SIW reject a temporal task; so does LM-cut (the RPG heuristics relax it)."""
    environment = _environment()
    brfs_solver = lifted.deterministic.brfs.Solver(environment)
    with pytest.raises(ValueError, match="temporal"):
        lifted.deterministic.iw.find_solution(brfs_solver, 1, lifted.deterministic.iw.Options())
    with pytest.raises(ValueError, match="temporal"):
        lifted.LMCutHeuristic(_task())
