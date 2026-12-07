# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pathlib import Path
from types import ModuleType

import pytest
from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task
from pyyggdrasil.execution import ExecutionContext

from pytyr.formalism import OptimizationDirection, Parser
from pytyr.planning import ground, lifted

TASKS = Path(__file__).resolve().parents[5] / "tests/support/data/planning/tasks"


def _task(module: ModuleType, domain: Path, problem: Path) -> ground.Task | lifted.Task:
    options = ParserOptions()
    task = lifted.Task(Parser(str(domain), options).parse_task(str(problem), options))
    if module is lifted:
        return task
    return task.instantiate_ground_task(ExecutionContext(1), lifted.GroundTaskInstantiationOptions()).task


def _services(module: ModuleType, task: ground.Task | lifted.Task):  # noqa: ANN202
    execution = ExecutionContext(1)
    return (
        module.SuccessorGenerator(task, execution),
        module.StateRepository(task),
        module.AxiomEvaluator(task, execution),
    )


def _initial_transition(
    module: ModuleType, repository: ground.StateRepository | lifted.StateRepository
) -> tuple[
    ground.TransitionVariantBuilder | lifted.TransitionVariantBuilder,
    ground.TransitionVariantBuilderView | lifted.TransitionVariantBuilderView,
]:
    """The initial transition, a label of its own (its builder and the view of it, which must outlive it)."""
    label = module.TransitionVariantBuilder()
    label.set_variant(module.InitialTransitionBuilder())
    return label, label.view(repository)


def _initial_distribution(
    environment: ground.probabilistic.Environment | lifted.probabilistic.Environment,
) -> ground.probabilistic.SuccessorBuilder | lifted.probabilistic.SuccessorBuilder:
    """The task's initial distribution: the successor of the initial node by the initial transition."""
    if isinstance(environment, lifted.probabilistic.Environment):
        lifted_repository = environment.state_repository()
        lifted_label = lifted.TransitionVariantBuilder(lifted.InitialTransitionBuilder())
        lifted_node = lifted_repository.initial_node(environment.axiom_evaluator())
        return environment.successor(lifted_node, lifted_label.view(lifted_repository))
    repository = environment.state_repository()
    label = ground.TransitionVariantBuilder(ground.InitialTransitionBuilder())
    initial_node = repository.initial_node(environment.axiom_evaluator())
    return environment.successor(initial_node, label.view(repository))


@pytest.mark.parametrize("module", [lifted, ground])
def test_a_probabilistic_initial_state_is_the_initial_distribution(module: ModuleType) -> None:
    """A coin (heads 0.6, else nothing) and a die (three faces): six initial outcomes, their probabilities summing to 1.

    The deterministic environment rejects the task.
    """
    task = _task(module, TASKS / "ppddl/domain_initial.pddl", TASKS / "ppddl/initial-1.pddl")
    assert len(task.task().initial_outcomes()) == 2 + 3
    environment = module.probabilistic.Environment(*_services(module, task))
    initial = _initial_distribution(environment)
    assert isinstance(
        initial.view(environment.state_repository()).label().variant(), module.InitialTransitionBuilderView
    )
    outcomes = initial.view(environment.state_repository()).outcomes()
    assert len(outcomes) == 6
    assert sum(outcome.probability() for outcome in outcomes) == pytest.approx(1.0)
    assert sorted(round(outcome.probability(), 6) for outcome in outcomes) == sorted(
        round(heads * face, 6) for heads in (0.6, 0.4) for face in (0.2, 0.3, 0.5)
    )
    environment.axiom_evaluator().extend(initial, environment.state_repository())
    stored = environment.state_repository().insert(initial)
    assert len(stored.view(environment.state_repository()).outcomes()) == 6
    with pytest.raises(ValueError, match="deterministic"):
        module.deterministic.Environment(*_services(module, task))


@pytest.mark.parametrize("module", [lifted, ground])
def test_rewards_and_the_goal_reward_are_exposed(module: ModuleType) -> None:
    """The ppddl_rewards task of loki: an outcome's reward is the change of (reward), a fluent.

    Each flip decreases (reward); the goal reward and the maximized metric are the task's.
    """
    task = _task(module, TASKS / "ppddl/domain_rewards.pddl", TASKS / "ppddl/rewards-1.pddl")
    assert task.task().goal_reward() == 500
    metric = task.task().metric()
    assert metric is not None
    assert metric.optimization_direction() == OptimizationDirection.Maximize
    environment = module.probabilistic.Environment(*_services(module, task))
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    assert task.task().direction() == OptimizationDirection.Maximize
    (flip,) = environment.successors(initial)
    outcomes = flip.outcomes()
    assert sorted(round(outcome.probability(), 6) for outcome in outcomes) == [round(1 / 3, 6), round(2 / 3, 6)]
    assert all(module.reward(initial.state(), outcome.node().state()) == -1 for outcome in outcomes)


@pytest.mark.parametrize("module", [lifted, ground])
def test_an_ippc2004_task_has_probabilistic_successors(module: ModuleType) -> None:
    """ippc2004 bw-nc-pc: every successor's outcomes sum to 1; its initial state is certain (one initial outcome)."""
    task_files = fetch_task("probabilistic/tests/ippc2004-bw-nc-pc/test-1.pddl")
    task = _task(module, task_files.domain_path, task_files.task_path)
    environment = module.probabilistic.Environment(*_services(module, task))
    initial_distribution = _initial_distribution(environment).view(environment.state_repository()).outcomes()
    assert len(initial_distribution) == 1
    assert initial_distribution[0].probability() == 1
    initial = environment.state_repository().initial_node(environment.axiom_evaluator())
    successors = environment.successors(initial)
    assert successors
    for successor in successors:
        assert sum(outcome.probability() for outcome in successor.outcomes()) == pytest.approx(1.0)
    # The initial transition follows the initial node only.
    _label, view = _initial_transition(module, environment.state_repository())
    with pytest.raises(ValueError, match="initial node only"):
        environment.successor(successors[0].outcomes()[0].node(), view)
