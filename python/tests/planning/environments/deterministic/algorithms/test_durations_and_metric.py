# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import math
from pathlib import Path

import pytest
from pypddl.formalism import ParserOptions
from pyyggdrasil.execution import ExecutionContext

from pytyr import planning
from pytyr.formalism import OptimizationDirection, Parser
from pytyr.planning import ground, lifted

TASKS = Path(__file__).resolve().parents[6] / "tests/support/data/planning/tasks"


def _task(domain: Path, problem: Path) -> lifted.Task:
    options = ParserOptions()
    parser = Parser(str(domain), options)
    return lifted.Task(parser.parse_task(str(problem), options))


def _environment(domain: Path, problem: Path) -> lifted.deterministic.Environment:
    task = _task(domain, problem)
    execution = ExecutionContext(1)
    return lifted.deterministic.Environment(
        lifted.SuccessorGenerator(task, execution),
        lifted.StateRepository(task),
        lifted.AxiomEvaluator(task, execution),
        lifted.MonitorProgram(task, execution),
    )


def _ground_environment(domain: Path, problem: Path) -> ground.deterministic.Environment:
    options = ParserOptions()
    parser = Parser(str(domain), options)
    lifted_task = lifted.Task(parser.parse_task(str(problem), options))
    execution = ExecutionContext(1)
    task = lifted_task.instantiate_ground_task(execution, lifted.GroundTaskInstantiationOptions()).task
    return ground.deterministic.Environment(
        ground.SuccessorGenerator(task, execution),
        ground.StateRepository(task),
        ground.AxiomEvaluator(task, execution),
        ground.MonitorProgram(task, execution),
    )


def _replays(environment: lifted.deterministic.Environment, plan: lifted.deterministic.OwnedPlanBuilderView) -> bool:
    """Whether each label of the plan can happen in the state its step starts from, reaching the step's state."""
    node = plan.start_node()
    for step in plan.labeled_succ_nodes():
        successor = environment.successor(node, step.label())
        assert successor is not None
        environment.state_repository().find(successor)
        environment.axiom_evaluator().extend(successor)
        if not environment.successor_generator().applicable(successor, environment.monitors()):
            return False
        reached = environment.state_repository().insert(successor).node()
        if reached.state().unpack().pack() != step.node().state().unpack().pack():
            return False
        node = reached
    return True


def test_a_duration_in_a_condition_and_an_effect_is_a_variable() -> None:
    """?duration in a start condition bounds the duration; the fuel an end effect leaves depends on it.

    The bound folds into the network (no solver), the fuel is a value of the goal state's temporal part.
    """
    environment = _environment(TASKS / "durations/domain_condition.pddl", TASKS / "durations/condition-1.pddl")
    result = lifted.deterministic.astar_eager.find_solution(
        environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
    )
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert _replays(environment, result.plan)
    assert result.plan.cost() == 1
    parts = result.plan.goal_node().state().unpack().timeline()
    assert len(parts.values()) == 1
    assert len(parts.constraints()) == 0
    assert environment.successor_generator().solver().statistics().checks == 0


def test_a_nonlinear_constraint_over_a_duration_is_the_solvers() -> None:
    """A condition over the square of a duration is checked by the solver, whose timeout is configurable."""
    environment = _environment(TASKS / "durations/domain_nonlinear.pddl", TASKS / "durations/nonlinear-1.pddl")
    solver = environment.successor_generator().solver()
    solver.options = solver.options
    result = lifted.deterministic.astar_eager.find_solution(
        environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
    )
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert _replays(environment, result.plan)
    assert solver.statistics().checks > 0
    # The plan's schedule: a time per step, the charge's duration 3 at least (what using it needs).
    assert len(result.plan.times()) == result.plan.length()
    assert max(duration for duration in result.plan.durations() if not math.isnan(duration)) >= 3 - 1e-9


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
    """A node accumulates both; its metric is their sum; the searches, keeping one value per state, reject it."""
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
    with pytest.raises(ValueError, match="combines"):
        lifted.deterministic.astar_eager.find_solution(
            environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
        )


def test_a_maximized_metric_is_exposed_and_the_searches_reject_it() -> None:
    """The task's direction is maximize, a node's cost the metric negated; the searches reject the task."""
    assert _task(TASKS / "maximize/domain.pddl", TASKS / "maximize/maximize-1.pddl").task().direction() == OptimizationDirection.Maximize
    environment = _environment(TASKS / "maximize/domain.pddl", TASKS / "maximize/maximize-1.pddl")
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    successor = environment.successors(initial)[0].node()
    assert successor.metric() == 3
    assert successor.cost() == -3
    with pytest.raises(ValueError, match="maximizes"):
        lifted.deterministic.astar_eager.find_solution(
            environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
        )


def test_a_when_over_a_duration_splits_its_transition_into_both_cases() -> None:
    """The end's conditional effect holds where the duration exceeds 5.

    Two successors of the one end, each case's side a constraint (folded into the network: no solver check), the
    label the case; a search takes the case that reaches the goal.
    """
    environment = _environment(TASKS / "durations/domain_when_split.pddl", TASKS / "durations/when_split-1.pddl")
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    (started,) = environment.successors(initial)
    ends = environment.successors(started.node())
    big = {
        tuple(end.label().branch()): any("big" in str(atom) for atom in end.node().state().unpack().fluent_atoms())
        for end in ends
    }
    assert big == {(): False, (1,): True}
    assert environment.successor_generator().solver().statistics().checks == 0
    (with_big,) = [end for end in ends if list(end.label().branch()) == [1]]
    plan = environment.replay_transitions(initial, [started.label(), with_big.label()])
    assert plan.durations()[0] > 5
    result = lifted.deterministic.astar_eager.find_solution(
        environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
    )
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert result.plan.durations()[0] > 5


def test_a_ground_when_over_a_duration_splits_its_transition_into_both_cases() -> None:
    """As the lifted one, on the ground task."""
    environment = _ground_environment(TASKS / "durations/domain_when_split.pddl", TASKS / "durations/when_split-1.pddl")
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    (started,) = environment.successors(initial)
    ends = environment.successors(started.node())
    big = {
        tuple(end.label().branch()): any("big" in str(atom) for atom in end.node().state().unpack().fluent_atoms())
        for end in ends
    }
    assert big == {(): False, (1,): True}
    result = ground.deterministic.astar_eager.find_solution(
        environment, ground.BlindHeuristic(), ground.deterministic.astar_eager.Options()
    )
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert result.plan.durations()[0] > 5


def test_an_axiom_over_a_duration_splits_its_transition_into_both_cases() -> None:
    """The level the end assigns is the duration.

    The axiom deriving high where it exceeds 5 splits the end: one successor with high (its schedule's duration past
    5), one without (which reaches no goal).
    """
    environment = _environment(TASKS / "durations/domain_axiom_split.pddl", TASKS / "durations/axiom_split-1.pddl")
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    (started,) = environment.successors(initial)
    ends = environment.successors(started.node())
    high = {tuple(end.label().branch()): len(end.node().state().unpack().derived_atoms()) for end in ends}
    assert high == {(): 0, (1,): 1}
    (with_high,) = [end for end in ends if list(end.label().branch()) == [1]]
    plan = environment.replay_transitions(initial, [started.label(), with_high.label()])
    assert plan.durations()[0] > 5
    (without_high,) = [end for end in ends if list(end.label().branch()) == []]
    with pytest.raises(ValueError, match="goal"):
        environment.replay_transitions(initial, [started.label(), without_high.label()])


def test_a_ground_axiom_over_a_duration_splits_its_transition_into_both_cases() -> None:
    """As the lifted one, on the ground task."""
    environment = _ground_environment(
        TASKS / "durations/domain_axiom_split.pddl", TASKS / "durations/axiom_split-1.pddl"
    )
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    (started,) = environment.successors(initial)
    ends = environment.successors(started.node())
    high = {tuple(end.label().branch()): len(end.node().state().unpack().derived_atoms()) for end in ends}
    assert high == {(): 0, (1,): 1}
    result = ground.deterministic.astar_eager.find_solution(
        environment, ground.BlindHeuristic(), ground.deterministic.astar_eager.Options()
    )
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert result.plan.durations()[0] > 5


def test_a_cost_over_a_duration_is_an_expression_and_a_plan_costs_it_at_its_schedule() -> None:
    """The end increases total-cost by the duration (2 to 10).

    The node's total-cost an expression, its metric too; the plan's schedule minimizes it (2, proven); the searches
    reject the task.
    """
    environment = _environment(TASKS / "durations/domain_symbolic_cost.pddl", TASKS / "durations/symbolic_cost-1.pddl")
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    (started,) = environment.successors(initial)
    (end,) = environment.successors(started.node())
    node = end.node()
    assert not node.metric_fixed()
    assert node.total_cost_expression().number() is None
    assert node.metric_expression(environment.monitors()).number() is None
    assert "?d" in str(node.total_cost_expression())
    with pytest.raises(ValueError, match="durations"):
        node.cost()
    plan = environment.replay_transitions(initial, [started.label(), end.label()])
    assert plan.schedule_optimal()
    assert plan.metric() == pytest.approx(2)
    assert plan.total_cost() == pytest.approx(2)
    assert plan.cost() == pytest.approx(2)
    assert plan.durations()[0] == pytest.approx(2)
    with pytest.raises(ValueError, match="durations not fixed"):
        lifted.deterministic.astar_eager.find_solution(
            environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
        )


def test_a_metric_over_a_duration_has_an_optimal_schedule_where_it_is_linear() -> None:
    """The level is 10 minus the duration (1 to 4).

    Minimized at 4 (6, proven); the area is its square, which no linear optimization decides: a schedule meeting the
    plan, not proven optimal.
    """
    for problem, optimal in [("symbolic_metric-1.pddl", True), ("symbolic_metric-2.pddl", False)]:
        environment = _environment(TASKS / "durations/domain_symbolic_metric.pddl", TASKS / "durations" / problem)
        initial = environment.state_repository().initial_node(environment.axiom_evaluator())
        (started,) = environment.successors(initial)
        (end,) = environment.successors(started.node())
        assert not end.node().metric_fixed()
        assert end.node().total_cost_expression().number() is not None
        plan = environment.replay_transitions(initial, [started.label(), end.label()])
        assert plan.schedule_optimal() == optimal
        duration = plan.durations()[0]
        if optimal:
            assert plan.metric() == pytest.approx(6)
            assert duration == pytest.approx(4)
        else:
            assert 1 - 1e-9 <= duration <= 4 + 1e-9
            assert plan.metric() == pytest.approx(duration**2)
