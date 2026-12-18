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


def test_no_happening_comes_later_than_the_next_timed_literal() -> None:
    environment = _environment(TASKS / "timed-mutex/domain_deadline.pddl", TASKS / "timed-mutex/deadline-2.pddl")
    node: lifted.NodeBuilderView = environment.state_repository().initial_node(environment.axiom_evaluator())

    def successor(transition: type) -> lifted.NodeBuilderView:
        return next(s.node() for s in environment.successors(node) if isinstance(s.label().variant(), transition))

    def ends() -> bool:
        return any(
            isinstance(s.label().variant(), lifted.EndTransitionBuilderView) for s in environment.successors(node)
        )

    # The job starts at 0 and ends at 0.8: only once the literals at 0 and 0.4 have happened (positions count the
    # literals of one time as one: the two at 0.4 happen together), no later than the one at 0.8.
    node = successor(lifted.ActionTransitionBuilderView)
    for next_literal in (1, 2):
        assert not ends()
        node = successor(lifted.TimedLiteralTransitionBuilderView)
        assert node.state().unpack().timeline().next_timed_literal().value == next_literal
    assert ends()

    astar = lifted.deterministic.astar_eager
    brfs = lifted.deterministic.brfs
    gbfs = lifted.deterministic.gbfs_lazy
    for result in (
        astar.find_solution(environment, lifted.BlindHeuristic(), astar.Options()),
        brfs.find_solution(environment, brfs.Options()),
        gbfs.find_solution(environment, lifted.BlindHeuristic(), gbfs.Options()),
    ):
        plan = result.plan
        assert plan is not None
        assert sorted(plan.times()) == pytest.approx([0, 0, 0.4, 0.8])
        replay = environment.replay_transitions(plan.start_node(), [step.label() for step in plan.successors()])
        assert replay.times() == pytest.approx(plan.times())


@pytest.mark.parametrize(
    ("requirements", "initial", "goal", "expected"),
    [
        (":durative-actions", "(sun)", "(lit)", []),
        (":timed-initial-literals", "(at 4 (lamp))", "(closed)", planning.SearchStatus.UNSOLVABLE),
        (":timed-initial-literals", "(sun) (at 3 (not (sun)))", "(lit)", planning.SearchStatus.EXHAUSTED),
        (":timed-initial-literals", "(sun) (at 3 (not (sun))) (at 3 (lamp))", "(lit)", []),
        (":timed-initial-literals", "(sun) (at 3 (not (sun))) (at 5 (lamp)) (at 8 (closed))", "(lit)", [3, 5]),
        (":timed-initial-literals", "(at 4 (lamp)) (at 9 (closed))", "(lit)", [4]),
        (
            ":timed-initial-literals :negative-preconditions",
            "(at 4 (closed)) (at 7 (not (closed)))",
            "(not (closed))",
            [4, 7],
        ),
    ],
)
def test_temporal_requirements_without_durative_actions(
    requirements: str, initial: str, goal: str, expected: list[int] | planning.SearchStatus
) -> None:
    options = ParserOptions()
    options.strict = True
    options.add_action_costs = False
    parser = Parser(
        """(define (domain lighting)
          (:requirements :strips :derived-predicates)
          (:predicates (sun) (lamp) (lit) (closed))
          (:derived (lit) (sun))
          (:derived (lit) (lamp)))""",
        None,
        options,
    )
    problem = f"""(define (problem light) (:domain lighting) (:requirements {requirements})
      (:init {initial}) (:goal {goal}) (:metric minimize (total-time)))"""
    task = lifted.Task(parser.parse_task(problem, None, options))
    execution = ExecutionContext(1)
    repository = lifted.StateRepository(task)
    axioms = lifted.AxiomEvaluator(task, execution)
    environment = lifted.deterministic.Environment(lifted.SuccessorGenerator(task, execution), repository, axioms)
    start = repository.initial_node(axioms)
    state = start.state().unpack()
    strategy = lifted.ConjunctiveGoalStrategy(axioms)
    satisfied = strategy.is_static_goal_satisfied(task) and strategy.is_dynamic_goal_satisfied(state, state)
    assert satisfied == (expected == [])
    assert repository.num_states() == 1
    assert state.timeline().next_timed_literal().value == 0
    if expected != []:
        with pytest.raises(ValueError, match="maintain the goal"):
            environment.replay_transitions(start, [])

    astar = lifted.deterministic.astar_eager
    result = astar.find_solution(environment, lifted.BlindHeuristic(), astar.Options())
    if isinstance(expected, planning.SearchStatus):
        assert result.status == expected
        assert result.plan is None
        return
    assert result.plan is not None
    assert result.plan.times() == expected
    assert result.plan.metric() == max(expected, default=0)
    labels = [step.label() for step in result.plan.successors()]
    replay = environment.replay_transitions(start, labels)
    assert replay.times() == expected
    assert replay.metric() == result.plan.metric()
    # Even explicitly replaying all remaining events must leave the earliest permanent goal time unchanged.
    node = replay.goal_node()
    while successors := environment.successors(node):
        (event,) = successors
        labels.append(event.label())
        node = event.node()
    full = environment.replay_transitions(start, labels)
    assert full.metric() == result.plan.metric()
    assert full.goal_node().total_time() == node.total_time()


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
