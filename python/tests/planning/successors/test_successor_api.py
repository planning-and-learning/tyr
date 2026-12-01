# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""The README's successor API, alike on one task.

The environments, the enumeration and its options, and the axiom step.
"""

from collections.abc import Sequence

import pytest
from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task
from pyyggdrasil.execution import ExecutionContext

from pytyr import formalism
from pytyr.planning import lifted


def test_the_three_levels_agree() -> None:
    task_files = fetch_task("classical/tests/gripper/test-1.pddl")
    parser_options = ParserOptions()
    parser = formalism.Parser(str(task_files.domain_path), parser_options)
    task = lifted.Task(parser.parse_task(str(task_files.task_path), parser_options))
    execution_context = ExecutionContext(1)
    axiom_evaluator = lifted.AxiomEvaluator(task, execution_context)
    monitors = lifted.MonitorProgram(task, execution_context)
    state_repository = lifted.StateRepository(task)
    successor_generator = lifted.SuccessorGenerator(task, execution_context)
    initial_node = state_repository.initial_node(axiom_evaluator)

    # Every step at once: kept, in the general environment each a classical action's one distribution of one outcome.
    general = lifted.general.Environment(successor_generator, state_repository, axiom_evaluator, monitors)
    simple = general.successors(initial_node)
    simple_metrics = sorted(successor.distributions()[0].outcomes()[0].node().metric() for successor in simple)
    assert simple
    assert all(len(successor.distributions()) == 1 for successor in simple)

    # The steps apart, in place on the successor: the lookup, the axiom step, whether it can happen, interning.
    kept: list[lifted.general.SuccessorBuilder] = []

    def visit(successor: lifted.general.SuccessorBuilder) -> None:
        state_repository.find(successor)
        axiom_evaluator.extend(successor)
        assert successor_generator.applicable(successor, monitors)
        kept.append(state_repository.insert(successor))

    assert general.for_each_successor(initial_node, visit)
    assert len(kept) == len(simple)
    assert (
        sorted(successor.view().distributions()[0].outcomes()[0].node().metric() for successor in kept)
        == simple_metrics
    )

    # What a search uses: the deterministic environment, one successor state per transition, interned into a
    # labeled node.
    deterministic = lifted.deterministic.Environment(successor_generator, state_repository, axiom_evaluator, monitors)
    metrics: list[float] = []

    def visit_state(successor: lifted.deterministic.SuccessorBuilder) -> None:
        state_repository.find(successor)
        axiom_evaluator.extend(successor)
        assert successor_generator.applicable(successor, monitors)
        metrics.append(state_repository.insert(successor).node().metric())

    assert deterministic.for_each_successor(initial_node, visit_state)
    assert sorted(metrics) == simple_metrics

    # A callback that returns False stops.
    seen: list[float] = []
    assert not deterministic.for_each_successor(
        initial_node, lambda successor: seen.append(successor.accumulators.total_cost) or False
    )
    assert len(seen) == 1

    # Its options. accept prunes by label, before a successor is generated.
    metrics = []
    assert deterministic.for_each_successor(initial_node, visit_state, accept=lambda _binding: False)
    assert metrics == []

    # arrange sees every label and returns the positions to generate, in order: here the last transition only, whose
    # label it keeps (stored) to apply it again below.
    picked: list[lifted.Transition] = []

    def last_only(labels: Sequence[lifted.TransitionLabel]) -> list[int]:
        picked.append(state_repository.insert(labels[-1]))
        return [len(labels) - 1]

    assert deterministic.for_each_successor(initial_node, visit_state, arrange=last_only)
    assert len(metrics) == 1
    assert metrics[0] in simple_metrics

    # stop ends the enumeration before the first transition.
    assert not deterministic.for_each_successor(initial_node, visit_state, stop=lambda: True)
    assert len(metrics) == 1

    # One known transition, without enumerating the node.
    successor = deterministic.successor(initial_node, picked[0])
    assert successor is not None
    state_repository.find(successor)
    axiom_evaluator.extend(successor)
    applied = state_repository.insert(successor)
    assert applied.node().metric() == metrics[0]
    assert applied.pack().label == picked[0].index()
    # Interning consumed the successor.
    with pytest.raises(ValueError, match="consumed"):
        state_repository.insert(successor)

    # A successor not closed under the axioms is neither applicable nor interned.
    def visit_unclosed(successor: lifted.deterministic.SuccessorBuilder) -> bool:
        with pytest.raises(RuntimeError, match="not closed under the axioms"):
            successor_generator.applicable(successor, monitors)
        with pytest.raises(RuntimeError, match="not closed under the axioms"):
            state_repository.insert(successor)
        return False

    deterministic.for_each_successor(initial_node, visit_unclosed)

    # Every step at once in the deterministic environment: labeled nodes, registered and their labels interned, or
    # (insert=False) their states closed under the axioms and nothing stored.
    interned = deterministic.successors(initial_node)
    assert sorted(labeled.node().metric() for labeled in interned) == simple_metrics
    built = deterministic.successors(initial_node, insert=False)
    assert sorted(labeled.node().metric() for labeled in built) == simple_metrics
    assert [str(labeled.node().state()) for labeled in built] == [str(labeled.node().state()) for labeled in interned]

    # The deterministic axiom step without interning: a labeled node of its own, valid after the callback.
    own: list[lifted.deterministic.OwnedLabeledNodeBuilderView] = []

    def visit_extended(successor: lifted.deterministic.SuccessorBuilder) -> None:
        axiom_evaluator.extend(successor)
        own.append(successor.labeled_node())

    assert deterministic.for_each_successor(initial_node, visit_extended)
    assert sorted(labeled.node().metric() for labeled in own) == simple_metrics
    assert [str(labeled.label()) for labeled in own] == [str(labeled.label()) for labeled in built]

    # Where nature acts, without interning: the same outcomes.
    unstored = general.successors(initial_node, insert=False)
    assert len(unstored) == len(simple)

    # A classical task fits every environment: under an adversary or chance alone, one outcome per transition.
    for environment in (
        lifted.nondeterministic.Environment(successor_generator, state_repository, axiom_evaluator, monitors),
        lifted.probabilistic.Environment(successor_generator, state_repository, axiom_evaluator, monitors),
    ):
        successors = environment.successors(initial_node)
        assert sorted(successor.outcomes()[0].node().metric() for successor in successors) == simple_metrics
        assert all(len(successor.outcomes()) == 1 for successor in successors)
