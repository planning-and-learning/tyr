# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from types import ModuleType

import pytest
from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task

from pytyr.formalism import Parser
from pytyr.planning import ground, lifted

Summary = tuple[str, list[tuple[int, float]]]
SuccessorBuilder = (
    ground.deterministic.SuccessorBuilder
    | ground.nondeterministic.SuccessorBuilder
    | ground.probabilistic.SuccessorBuilder
    | ground.general.SuccessorBuilder
    | lifted.deterministic.SuccessorBuilder
    | lifted.nondeterministic.SuccessorBuilder
    | lifted.probabilistic.SuccessorBuilder
    | lifted.general.SuccessorBuilder
)
SuccessorView = (
    ground.deterministic.SuccessorBuilderView
    | ground.nondeterministic.SuccessorBuilderView
    | ground.probabilistic.SuccessorBuilderView
    | ground.general.SuccessorBuilderView
    | lifted.deterministic.SuccessorBuilderView
    | lifted.nondeterministic.SuccessorBuilderView
    | lifted.probabilistic.SuccessorBuilderView
    | lifted.general.SuccessorBuilderView
    | ground.deterministic.OwnedSuccessorBuilderView
    | ground.nondeterministic.OwnedSuccessorBuilderView
    | ground.probabilistic.OwnedSuccessorBuilderView
    | ground.general.OwnedSuccessorBuilderView
    | lifted.deterministic.OwnedSuccessorBuilderView
    | lifted.nondeterministic.OwnedSuccessorBuilderView
    | lifted.probabilistic.OwnedSuccessorBuilderView
    | lifted.general.OwnedSuccessorBuilderView
)


def _summary(successor: SuccessorView) -> Summary:
    """A successor of the general environment (a view of one of its kinds): its label, and each distribution's size.

    Each distribution's size and probability sum: a deterministic successor one distribution of one outcome, a
    nondeterministic one one of one outcome per outcome, a probabilistic one one of its outcomes.

    The label is its transition: its kind and its action binding.
    """
    if isinstance(
        successor,
        (
            ground.deterministic.SuccessorBuilderView,
            ground.deterministic.OwnedSuccessorBuilderView,
            lifted.deterministic.SuccessorBuilderView,
            lifted.deterministic.OwnedSuccessorBuilderView,
        ),
    ):
        sizes = [(1, 1.0)]
    elif isinstance(
        successor,
        (
            ground.nondeterministic.SuccessorBuilderView,
            ground.nondeterministic.OwnedSuccessorBuilderView,
            lifted.nondeterministic.SuccessorBuilderView,
            lifted.nondeterministic.OwnedSuccessorBuilderView,
        ),
    ):
        sizes = [(1, 1.0) for _ in successor.outcomes()]
    elif isinstance(
        successor,
        (
            ground.probabilistic.SuccessorBuilderView,
            ground.probabilistic.OwnedSuccessorBuilderView,
            lifted.probabilistic.SuccessorBuilderView,
            lifted.probabilistic.OwnedSuccessorBuilderView,
        ),
    ):
        sizes = [(len(successor.outcomes()), float(sum(outcome.probability() for outcome in successor.outcomes())))]
    else:
        sizes = [
            (len(distribution.outcomes()), float(sum(outcome.probability() for outcome in distribution.outcomes())))
            for distribution in successor.distributions()
        ]
    return (str(successor.label()), sorted(sizes))


def _lifted_task(name: str) -> lifted.Task:
    task_files = fetch_task(f"{name}/test-1.pddl")
    options = ParserOptions()
    return lifted.Task(Parser(str(task_files.domain_path), options).parse_task(str(task_files.task_path), options))


def _summaries(module: ModuleType, task: ground.Task | lifted.Task) -> list[Summary]:
    """The summaries of the successors of the task's initial node; the three steps keep a successor."""
    repository = module.StateRepository(task)
    evaluator = module.AxiomEvaluator(task)
    generator = module.SuccessorGenerator(task)
    result: list[Summary] = []
    environment = module.general.Environment(generator, repository, evaluator)

    def collect(successor: SuccessorBuilder) -> None:
        # Each successor as the builder of its kind.
        built = len(_summary(successor.view(repository))[1])
        repository.find(successor)
        evaluator.extend(successor, repository)
        assert generator.applicable(successor, repository)
        summary = _summary(repository.insert(successor))  # its label stored: alike ground and lifted
        assert len(summary[1]) == built
        result.append(summary)

    environment.for_each_successor(repository.initial_node(evaluator), collect)
    return sorted(result)


@pytest.mark.parametrize("name", ["nondeterministic/tests/ipc2008-faults", "probabilistic/tests/ippc2004-bw-nc-pc-nr"])
def test_successors_are_distributions(name: str) -> None:
    """Successors are sets of distributions summing to 1, alike ground and lifted; some have several outcomes."""
    task = _lifted_task(name)
    summaries = _summaries(lifted, task)
    assert summaries == _summaries(ground, task.instantiate_ground_task().task)
    for _, distributions in summaries:
        for size, total in distributions:
            assert size > 0
            assert total == pytest.approx(1.0)
    assert any(len(distributions) > 1 or distributions[0][0] > 1 for _, distributions in summaries)


def _environment_outcomes(environment: ModuleType, module: ModuleType, task: ground.Task | lifted.Task) -> list[int]:
    """The number of outcomes of each successor of the task's initial node.

    The environment is one whose successors hold them.
    """
    repository = module.StateRepository(task)
    evaluator = module.AxiomEvaluator(task)
    generator = module.SuccessorGenerator(task)
    successors = environment.Environment(generator, repository, evaluator).successors(
        repository.initial_node(evaluator)
    )
    return sorted(len(successor.outcomes()) for successor in successors)


def test_environments_follow_a_tasks_effects() -> None:
    """A oneof task has an adversary's outcomes, a probabilistic one chance's; neither is deterministic."""
    oneof = _lifted_task("nondeterministic/tests/ipc2008-faults")
    probabilistic = _lifted_task("probabilistic/tests/ippc2004-bw-nc-pc-nr")

    for task, fitting, other in (
        (oneof, lifted.nondeterministic, lifted.probabilistic),
        (probabilistic, lifted.probabilistic, lifted.nondeterministic),
    ):
        generator = lifted.SuccessorGenerator(task)
        repository = lifted.StateRepository(task)
        evaluator = lifted.AxiomEvaluator(task)
        fitting.Environment(generator, repository, evaluator)
        lifted.general.Environment(generator, repository, evaluator)
        for unfit in (lifted.deterministic, other):
            with pytest.raises(ValueError, match="environment"):
                unfit.Environment(generator, repository, evaluator)

    # An adversary's outcomes: several where a oneof fires, alike ground and lifted.
    outcomes = _environment_outcomes(lifted.nondeterministic, lifted, oneof)
    assert outcomes == _environment_outcomes(ground.nondeterministic, ground, oneof.instantiate_ground_task().task)
    assert outcomes
    assert outcomes[-1] > 1

    # Chance's outcomes: their probabilities sum to 1.
    repository = lifted.StateRepository(probabilistic)
    evaluator = lifted.AxiomEvaluator(probabilistic)
    generator = lifted.SuccessorGenerator(probabilistic)
    successors = lifted.probabilistic.Environment(generator, repository, evaluator).successors(
        repository.initial_node(evaluator)
    )
    assert successors
    for successor in successors:
        assert sum(outcome.probability() for outcome in successor.outcomes()) == pytest.approx(1.0)
    assert any(len(successor.outcomes()) > 1 for successor in successors)
