# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""The README's successor API, alike on one task.

The environments, the enumeration and its options, and the axiom step.
"""

from collections.abc import Sequence

import pytest
from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task
from python.tests.planning.support.components import LiftedTransitionLabel

from pytyr import formalism
from pytyr.planning import lifted


def test_the_three_levels_agree() -> None:
    task_files = fetch_task("classical/tests/gripper/test-1.pddl")
    parser_options = ParserOptions()
    parser = formalism.Parser(str(task_files.domain_path), parser_options)
    task = lifted.Task(parser.parse_task(str(task_files.task_path), parser_options))
    axiom_evaluator = lifted.AxiomEvaluator(task)
    state_repository = lifted.StateRepository(task)
    successor_generator = lifted.SuccessorGenerator(task)
    initial_node = state_repository.initial_node()

    # Every step at once: kept, in the general environment each a classical action's successor deterministic.
    general = lifted.general.Environment(successor_generator, state_repository, axiom_evaluator)
    by_kind = general.successors(initial_node)
    simple = by_kind.deterministic
    simple_metrics = sorted(successor.node().metric() for successor in simple)
    assert simple
    assert not by_kind.nondeterministic
    assert not by_kind.probabilistic
    assert not by_kind.general

    # The steps apart, in place on the successor: the lookup, whether it can happen, interning.
    kept: list[lifted.deterministic.OwnedSuccessorBuilderView] = []

    def visit(
        successor: lifted.deterministic.SuccessorBuilder
        | lifted.nondeterministic.SuccessorBuilder
        | lifted.probabilistic.SuccessorBuilder
        | lifted.general.SuccessorBuilder,
    ) -> None:
        assert isinstance(successor, lifted.deterministic.SuccessorBuilder)
        state_repository.find(successor)
        assert successor_generator.applicable(successor, state_repository, axiom_evaluator)
        kept.append(state_repository.insert(successor))

    assert general.for_each_successor(initial_node, visit)
    assert len(kept) == len(simple)
    assert sorted(successor.node().metric() for successor in kept) == simple_metrics

    # What a search uses: the deterministic environment, one successor state per transition, interned into a
    # successor.
    deterministic = lifted.deterministic.Environment(successor_generator, state_repository, axiom_evaluator)
    metrics: list[float] = []

    def visit_state(successor: lifted.deterministic.SuccessorBuilder) -> None:
        state_repository.find(successor)
        assert successor_generator.applicable(successor, state_repository, axiom_evaluator)
        metrics.append(state_repository.insert(successor).node().metric())

    assert deterministic.for_each_successor(initial_node, visit_state)
    assert sorted(metrics) == simple_metrics

    # The node, extended already.
    metrics = []
    extended = axiom_evaluator.extend(initial_node)
    assert deterministic.for_each_successor(extended, visit_state)
    assert sorted(metrics) == simple_metrics
    kept = []
    assert general.for_each_successor(extended, visit)
    assert sorted(successor.node().metric() for successor in kept) == simple_metrics

    assert deterministic.successors(extended) == deterministic.successors(initial_node)

    # A callback that returns False stops.
    seen: list[float] = []
    assert not deterministic.for_each_successor(
        initial_node, lambda successor: seen.append(successor.view(state_repository).node().total_cost()) or False
    )
    assert len(seen) == 1

    # Its options. accept prunes by label, before a successor is generated.
    metrics = []
    assert deterministic.for_each_successor(initial_node, visit_state, accept=lambda _binding: False)
    assert metrics == []

    # arrange sees every label and returns the positions to generate, in order: here the last transition only, whose
    # label it keeps (a copy: the label is borrowed during the call) to apply it again below.
    picked: list[lifted.OwnedTransitionVariantBuilderView] = []

    def last_only(labels: Sequence[LiftedTransitionLabel]) -> list[int]:
        picked.append(labels[-1].clone())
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
    applied = state_repository.insert(successor)
    assert applied.node().metric() == metrics[0]
    assert str(applied.label()) == str(picked[0])
    # Interning consumed the successor.
    with pytest.raises(ValueError, match="consumed"):
        state_repository.insert(successor)

    # Every step at once in the deterministic environment: successors, registered and their labels interned, or
    # (insert=False) nothing stored.
    interned = deterministic.successors(initial_node)
    assert sorted(labeled.node().metric() for labeled in interned) == simple_metrics
    built = deterministic.successors(initial_node, insert=False)
    for labeled in built:
        with pytest.raises(ValueError, match="not interned"):
            labeled.node().state().index()
        with pytest.raises(ValueError, match="not registered"):
            labeled.node().state().pack()
    assert sorted(labeled.node().metric() for labeled in built) == simple_metrics
    assert [str(labeled.node().state()) for labeled in built] == [str(labeled.node().state()) for labeled in interned]

    # Where nature acts, without interning: the same outcomes.
    unstored = general.successors(initial_node, insert=False)
    assert len(unstored.deterministic) == len(simple)

    # A classical task fits every environment: under an adversary or chance alone, one outcome per transition.
    for environment in (
        lifted.nondeterministic.Environment(successor_generator, state_repository, axiom_evaluator),
        lifted.probabilistic.Environment(successor_generator, state_repository, axiom_evaluator),
    ):
        successors = environment.successors(initial_node)
        assert sorted(successor.outcomes()[0].node().metric() for successor in successors) == simple_metrics
        assert all(len(successor.outcomes()) == 1 for successor in successors)
