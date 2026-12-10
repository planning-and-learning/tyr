# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import math
from pathlib import Path

import pytest
from pypddl.formalism import ParserOptions
from pyyggdrasil.execution import ExecutionContext

from pytyr import planning
from pytyr.formalism import OptimizationDirection, Parser
from pytyr.planning import lifted

TASKS = Path(__file__).resolve().parents[6] / "tests/support/data/planning/tasks"


def _task(domain: Path, problem: Path) -> lifted.Task:
    options = ParserOptions()
    parser = Parser(str(domain), options)
    return lifted.Task(parser.parse_task(str(problem), options))


def _environment(domain: Path, problem: Path) -> lifted.deterministic.Environment:
    task = _task(domain, problem)
    execution = ExecutionContext(1)
    return lifted.deterministic.Environment(
        lifted.SuccessorGenerator(task, execution), lifted.StateRepository(task), lifted.AxiomEvaluator(task, execution)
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


@pytest.mark.parametrize("name", ["condition", "nonlinear"])
def test_a_duration_not_fixed_where_it_is_read_is_rejected(name: str) -> None:
    """Tyr reads ?duration only in effects of an action whose start fixes it.

    In a condition (condition), or in an effect of an action whose duration its bounds leave open (nonlinear), the
    translation rejects the task.
    """
    with pytest.raises(ValueError, match="duration"):
        _task(TASKS / f"durations/domain_{name}.pddl", TASKS / f"durations/{name}-1.pddl")


def test_a_duration_fixed_at_the_start_is_a_number_in_an_effect() -> None:
    """The charge lasts 3: the level its end effect raises by the square reaches what use needs (within tolerance)."""
    environment = _environment(TASKS / "durations/domain_edge_fixed.pddl", TASKS / "durations/edge_fixed-1.pddl")
    result = lifted.deterministic.astar_eager.find_solution(
        environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
    )
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert _replays(environment, result.plan)
    assert len(result.plan.times()) == result.plan.length()
    assert max(duration for duration in result.plan.durations() if not math.isnan(duration)) == pytest.approx(3)


def test_a_timed_when_applies_at_the_end_where_its_start_part_held() -> None:
    """Work gives its bonus only where it started ready: the plan prepares first."""
    environment = _environment(TASKS / "durations/domain_timed_when.pddl", TASKS / "durations/timed_when-1.pddl")
    result = lifted.deterministic.astar_eager.find_solution(
        environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
    )
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert _replays(environment, result.plan)
    assert result.plan.cost() == pytest.approx(3, abs=0.01)


def test_a_metric_reads_total_cost_and_total_time() -> None:
    """A node accumulates both; its metric is their sum, linear in them: A* finds the plan of metric 7."""
    environment = _environment(TASKS / "durations/domain_combined.pddl", TASKS / "durations/combined-1.pddl")
    node = environment.state_repository().initial_node(environment.axiom_evaluator())
    metrics: list[tuple[float, float, float]] = []
    while True:
        successors = environment.successors(node)
        if not successors:
            break
        node = successors[0].node()
        metrics.append((node.metric(), node.accumulators().total_cost, node.accumulators().total_time))
    assert metrics == [(0, 0, 0), (7, 5, 2)]
    result = lifted.deterministic.astar_eager.find_solution(
        environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
    )
    assert result.plan is not None
    assert result.plan.cost() == pytest.approx(7)


def test_a_maximized_metric_is_exposed_and_the_searches_reject_it() -> None:
    """The task's direction is maximize, a node's cost the metric negated; the searches reject the task."""
    assert (
        _task(TASKS / "maximize/domain.pddl", TASKS / "maximize/maximize-1.pddl").task().direction()
        == OptimizationDirection.Maximize
    )
    environment = _environment(TASKS / "maximize/domain.pddl", TASKS / "maximize/maximize-1.pddl")
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    successor = environment.successors(initial)[0].node()
    assert successor.metric() == 3
    assert successor.cost() == -3
    with pytest.raises(ValueError, match="maximizes"):
        lifted.deterministic.astar_eager.find_solution(
            environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
        )
