# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pathlib import Path
from types import ModuleType

from pypddl.formalism import ParserOptions
from pyyggdrasil.execution import ExecutionContext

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
        return type(transition).__name__, transition.open()
    return type(transition).__name__, 0


def _lifted_task() -> lifted.Task:
    options = ParserOptions()
    parser = Parser(str(TASKS / "work/domain.pddl"), options)
    return lifted.Task(parser.parse_task(str(TASKS / "work/work-1.pddl"), options))


def _successors(module: ModuleType, task: ground.Task | lifted.Task) -> tuple[list[Reached], list[Reached], int]:
    """The deterministic successors and the nondeterministic single outcomes of the initial node and its successors.

    Also how many deterministic transitions were not applicable.
    """
    execution = ExecutionContext(1)
    repository = module.StateRepository(task)
    evaluator = module.AxiomEvaluator(task, execution)
    generator = module.SuccessorGenerator(task, execution)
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
        deterministic.append((*kind_of(label), node.state().unpack().pack().index().value, node.metric()))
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
        nondeterministic.append((*kind_of(label), node.state().unpack().pack().index().value, node.metric()))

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
    for module, kind_task in ((lifted, task), (ground, task.instantiate_ground_task(ExecutionContext(1)).task)):
        deterministic, nondeterministic, not_applicable = _successors(module, kind_task)
        assert deterministic
        assert deterministic == nondeterministic
        assert not_applicable > 0
