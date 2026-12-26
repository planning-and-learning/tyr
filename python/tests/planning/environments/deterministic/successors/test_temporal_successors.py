# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pathlib import Path
from types import ModuleType

import pytest
from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task

from pytyr.formalism import Parser
from pytyr.planning import ground, lifted

TASKS = Path(__file__).resolve().parents[6] / "tests/support/data/planning/tasks"

# A transition's kind and the open action it ends, the reached state's index and the reached node's metric.
Reached = tuple[str, int, int, float]


def kind_of(
    label: ground.TransitionVariantBuilderView | lifted.TransitionVariantBuilderView,
) -> tuple[str, int]:
    """A transition's kind (the class of the builder it is) and the open action it ends (0 if none)."""
    transition = label.variant()
    if isinstance(transition, ground.EndTransitionBuilderView | lifted.EndTransitionBuilderView):
        assert str(label.binding()) == str(transition.binding())
        return type(transition).__name__, transition.open()
    if isinstance(transition, ground.ActionTransitionBuilderView | lifted.ActionTransitionBuilderView):
        assert str(label.binding()) == str(transition.binding())
    else:
        assert label.binding() is None
    return type(transition).__name__, 0


def _lifted_task() -> lifted.Task:
    options = ParserOptions()
    parser = Parser(str(TASKS / "work/domain.pddl"), options)
    return lifted.Task(parser.parse_task(str(TASKS / "work/work-1.pddl"), options))


def _successors(module: ModuleType, task: ground.Task | lifted.Task) -> tuple[list[Reached], list[Reached], int]:
    """The deterministic successors and the nondeterministic single outcomes of the initial node and its successors.

    Also how many deterministic transitions were not applicable.
    """
    repository = module.StateRepository(task)
    evaluator = module.AxiomEvaluator(task)
    generator = module.SuccessorGenerator(task)
    deterministic_environment = module.deterministic.Environment(generator, repository, evaluator)
    nondeterministic_environment = module.nondeterministic.Environment(generator, repository, evaluator)
    deterministic: list[Reached] = []
    nondeterministic: list[Reached] = []
    not_applicable = 0
    frontier = [repository.initial_node(evaluator)]
    reached_nodes: list[ground.SharedNodeBuilderView | lifted.SharedNodeBuilderView] = []

    def visit(successor: ground.deterministic.SuccessorBuilder | lifted.deterministic.SuccessorBuilder) -> None:
        nonlocal not_applicable
        repository.find(successor)
        evaluator.extend(successor, repository)
        if not generator.applicable(successor, repository):
            not_applicable += 1
            return
        labeled = repository.insert(successor)
        label, node = labeled.label(), labeled.node()
        deterministic.append((*kind_of(label), node.state().index().value, node.metric()))
        reached_nodes.append(node.unpack())

    def visit_outcomes(
        successor: ground.nondeterministic.SuccessorBuilder | lifted.nondeterministic.SuccessorBuilder,
    ) -> None:
        repository.find(successor)
        evaluator.extend(successor, repository)
        if not generator.applicable(successor, repository):
            return
        kept = repository.insert(successor).view(repository)
        outcomes = kept.outcomes()
        assert len(outcomes) == 1
        label, node = kept.label(), outcomes[0].node()
        nondeterministic.append((*kind_of(label), node.state().index().value, node.metric()))

    for _ in range(2):
        reached_nodes = []
        for node in frontier:
            deterministic_environment.for_each_successor(node, visit)
            nondeterministic_environment.for_each_successor(node, visit_outcomes)
        frontier = reached_nodes
    return sorted(deterministic), sorted(nondeterministic), not_applicable


def test_temporal_deterministic_successors_are_the_single_outcomes() -> None:
    """The deterministic successors of a temporal task are the nondeterministic environment's single outcomes.

    The task has no oneof and no probabilistic effects; alike ground and lifted; block started while work runs is not
    applicable.
    """
    task = _lifted_task()
    for module, kind_task in ((lifted, task), (ground, task.instantiate_ground_task().task)):
        deterministic, nondeterministic, not_applicable = _successors(module, kind_task)
        assert deterministic
        assert deterministic == nondeterministic
        assert not_applicable > 0


# Temporal test tasks: with timed initial literals (their successors past a timed literal), and with mutex groups of
# durative actions (the ground task's multi-valued variables).
TEMPORAL_TASKS = (
    "ipc2004-airport-temporal-time-windows-adl",
    "ipc2004-airport-temporal-time-windows-strips",
    "ipc2004-pipesworld-no-tankage-temporal-deadlines-strips",
    "ipc2004-satellite-complex-time-windows-strips",
    "ipc2004-satellite-time-time-windows-strips",
    "ipc2004-umts-flaw-temporal-strips",
    "ipc2004-umts-flaw-temporal-time-windows-strips",
    "ipc2004-umts-temporal-strips",
    "ipc2004-umts-temporal-time-windows-strips",
    "ipc2006-trucks-time-constraints-timed-initial-literals",
    "ipc2002-depots-time-simple-automatic",
    "ipc2002-driverlog-time-simple-automatic",
    "ipc2002-rovers-time-simple-automatic",
    "ipc2002-satellite-time-simple-automatic",
    "ipc2002-zenotravel-time-simple-automatic",
    "ipc2006-storage-time",
    "ipc2008-elevator-temporal-satisficing-strips",
    "ipc2011-openstacks-temporal-satisficing",
    "ipc2014-floor-tile-temporal-satisficing",
    "ipc2014-parking-temporal-satisficing",
)


def _named_successors(module: ModuleType, task: ground.Task | lifted.Task) -> list[tuple[str, tuple[str, ...], float]]:
    """The successors of the initial node and of its successors, each by its label, fluent atoms (names) and metric."""
    repository = module.StateRepository(task)
    evaluator = module.AxiomEvaluator(task)
    generator = module.SuccessorGenerator(task)
    environment = module.general.Environment(generator, repository, evaluator)
    result: list[tuple[str, tuple[str, ...], float]] = []
    frontier = [repository.initial_node(evaluator)]
    for _ in range(2):
        successors = [successor for node in frontier for successor in environment.successors(node).deterministic]
        for successor in successors:
            atoms = tuple(sorted(str(atom) for atom in successor.node().state().unpack().fluent_atoms()))
            result.append((str(successor.label()), atoms, round(successor.node().metric(), 6)))
        frontier = [successor.node() for successor in successors]
    return sorted(result)


@pytest.mark.parametrize("name", TEMPORAL_TASKS)
def test_temporal_successors_alike_ground_and_lifted(name: str) -> None:
    """Ground and lifted reach the same successors, by name and time, to depth two.

    Past a timed literal of the task too; and the ground task's mutex groups (its multi-valued variables) admit every
    state the lifted task reaches, at the same time.
    """
    fetched = fetch_task(f"temporal/tests/{name}/test-1.pddl")
    options = ParserOptions()
    task = lifted.Task(Parser(str(fetched.domain_path), options).parse_task(str(fetched.task_path), options))
    ground_task = task.instantiate_ground_task().task
    assert _named_successors(lifted, task) == _named_successors(ground, ground_task)
