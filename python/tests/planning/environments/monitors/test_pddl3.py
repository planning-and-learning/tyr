# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import re
from pathlib import Path
from types import ModuleType

import pytest
from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task
from pyyggdrasil.execution import ExecutionContext

from pytyr import planning
from pytyr.formalism import Parser
from pytyr.planning import ground, lifted

TASKS = Path(__file__).resolve().parents[5] / "tests/support/data/planning/tasks"


def _lifted_task(domain: Path, problem: Path) -> lifted.Task:
    options = ParserOptions()
    return lifted.Task(Parser(str(domain), options).parse_task(str(problem), options))


def _task(module: ModuleType, domain: Path, problem: Path) -> ground.Task | lifted.Task:
    task = _lifted_task(domain, problem)
    if module is lifted:
        return task
    return task.instantiate_ground_task(ExecutionContext(1), lifted.GroundTaskInstantiationOptions()).task


def _environment(module: ModuleType, task: ground.Task | lifted.Task):  # noqa: ANN202
    execution = ExecutionContext(1)
    return module.deterministic.Environment(
        module.SuccessorGenerator(task, execution),
        module.StateRepository(task),
        module.AxiomEvaluator(task, execution),
        module.MonitorProgram(task, execution),
    )


Node = ground.OwnedNodeBuilderView | lifted.OwnedNodeBuilderView
Successor = ground.deterministic.OwnedLabeledNodeBuilderView | lifted.deterministic.OwnedLabeledNodeBuilderView


def _violations(task: ground.Task | lifted.Task, node: Node, monitors: ground.MonitorProgram | lifted.MonitorProgram) -> dict[str, float]:
    """A node's violations by preference name."""
    names = [str(preference.name()) for preference in task.task().preferences()]
    return dict(zip(names, node.preference_violations(monitors), strict=True))


def _picked(successor: Successor) -> str:
    return str(successor.label())


@pytest.mark.parametrize("module", [lifted, ground])
def test_pddl3_constraints_and_preferences_are_monitored(module: ModuleType) -> None:
    """The pddl3_basic task of loki: hard constraints prune, preferences count, is-violated reads them.

    Picking b at once breaks (hold-during 1 3 (clear b)): no successor. Picking a leaves b and the table unheld (the
    universal goal preference all-held violated twice), b unheld (hold-b, weighted 2).
    """
    task = _task(module, TASKS / "pddl3/domain_basic.pddl", TASKS / "pddl3/basic-1.pddl")
    assert sorted(str(preference.name()) for preference in task.task().preferences()) == [
        "all-held",
        "careful",
        "hold-b",
        "tidy",
    ]
    environment = _environment(module, task)
    monitors = environment.monitors()
    assert len(monitors) > 0
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    assert _violations(task, initial, monitors) == {"all-held": 3, "careful": 0, "hold-b": 1, "tidy": 0}
    # The metric reads is-violated: decided where the plan ends, through the monitor program.
    assert not initial.metric_fixed()
    assert initial.metric_expression(monitors).number() == 2 * 1 + 3
    successors = environment.successors(initial)
    labels = sorted(_picked(successor) for successor in successors)
    assert len(labels) == 2
    assert not any(re.search(r"\bb\b", label) for label in labels)
    (held_a,) = [successor.node() for successor in successors if re.search(r"\ba\b", _picked(successor))]
    assert _violations(task, held_a, monitors) == {"all-held": 2, "careful": 0, "hold-b": 1, "tidy": 0}
    assert held_a.metric_expression(monitors).number() == 2 * 1 + 2
    assert len(held_a.state().unpack().monitors().entries()) > 0
    goal = module.ConjunctiveGoalStrategy(task, monitors)
    assert goal.is_dynamic_goal_satisfied(initial.state().unpack(), held_a.state().unpack())
    with pytest.raises(ValueError, match="is-violated"):
        module.deterministic.astar_eager.find_solution(
            environment, module.BlindHeuristic(), module.deterministic.astar_eager.Options()
        )


@pytest.mark.parametrize("module", [lifted, ground])
def test_trajectory_formulas_are_monitored(module: ModuleType) -> None:
    """The trajectory_formulas task of loki: nested future and past operators, intervals, quantifiers, a modal goal."""
    task = _task(module, TASKS / "pddl3/domain_trajectory.pddl", TASKS / "pddl3/trajectory-1.pddl")
    environment = _environment(module, task)
    assert len(environment.monitors()) >= 9
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    frontier = [initial]
    for _ in range(3):
        frontier = [successor.node() for node in frontier for successor in environment.successors(node)]
    for node in frontier:
        for entry in node.state().unpack().monitors().entries():
            # A progressed formula is a record of the task's repository: viewed through the state, printed as PDDL.
            assert str(entry.formula).startswith("(")


@pytest.mark.parametrize("module", [lifted, ground])
def test_a_quantified_constraint_is_monitored_sparsely(module: ModuleType) -> None:
    """Each of 20 balls must be inspected before it is held: picking one first is a dead end; the plan inspects b3.

    Only the bindings a state touches are tracked.
    """
    task = _task(module, TASKS / "pddl3/domain_sparse.pddl", TASKS / "pddl3/sparse-1.pddl")
    environment = _environment(module, task)
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    successors = environment.successors(initial)
    assert all("inspect" in _picked(successor) for successor in successors)
    assert len(successors) == 20
    for successor in successors:
        assert len(successor.node().state().unpack().monitors().entries()) <= 1
    result = module.deterministic.astar_eager.find_solution(
        environment, module.BlindHeuristic(), module.deterministic.astar_eager.Options()
    )
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert result.plan.cost() == 2
    goal_parts = result.plan.goal_node().state().unpack().monitors()
    assert len(goal_parts.entries()) <= 2


def test_timed_constraints_read_the_temporal_network() -> None:
    """Within, hold-during, hold-after and always-within read the temporal network of a temporal task.

    The plan meets them (b by 10, reported 1 after b); a tighter deadline (b by 4, b is made at 5 at the earliest)
    leaves no plan.
    """
    task = _lifted_task(TASKS / "pddl3/domain_timed.pddl", TASKS / "pddl3/timed-1.pddl")
    environment = _environment(lifted, task)
    result = lifted.deterministic.astar_eager.find_solution(
        environment, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
    )
    assert result.status == planning.SearchStatus.SOLVED
    assert result.plan is not None
    assert max(result.plan.times()) <= 10
    tight = _environment(lifted, _lifted_task(TASKS / "pddl3/domain_timed.pddl", TASKS / "pddl3/timed-2.pddl"))
    unsolved = lifted.deterministic.astar_eager.find_solution(
        tight, lifted.BlindHeuristic(), lifted.deterministic.astar_eager.Options()
    )
    assert unsolved.status == planning.SearchStatus.EXHAUSTED


def test_an_ipc2006_constraints_task_has_monitored_successors() -> None:
    """IPC-2006 trucks-time-constraints: deadlines (within) over a temporal task's deliveries."""
    task_files = fetch_task("temporal/tests/ipc2006-trucks-time-constraints/test-1.pddl")
    task = _lifted_task(task_files.domain_path, task_files.task_path)
    environment = _environment(lifted, task)
    assert len(environment.monitors()) == 3
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    successors = environment.successors(initial)
    assert successors
