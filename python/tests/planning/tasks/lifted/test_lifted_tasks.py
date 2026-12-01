# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pypddl.formalism import ParserOptions
from python.tests.planning.support.lifted import GRIPPER, Node
from pyyggdrasil.execution import ExecutionContext

from pytyr import planning
from pytyr.formalism import Parser


def test_a_lifted_task_leaves_its_formalism_task_usable() -> None:
    options = ParserOptions()
    parser = Parser(str(GRIPPER.domain_path), options)
    formalism_task = parser.parse_task(str(GRIPPER.task_path), options)
    text = repr(formalism_task)

    planning.lifted.Task(formalism_task)

    assert formalism_task.repository() is not None
    assert repr(formalism_task) == text


def test_lifted_tasks_of_one_formalism_task_write_into_their_own_layers() -> None:
    options = ParserOptions()
    formalism_task = Parser(str(GRIPPER.domain_path), options).parse_task(str(GRIPPER.task_path), options)
    frozen = len(formalism_task.fdr_context().variables())
    first = planning.lifted.Task(formalism_task)
    second = planning.lifted.Task(formalism_task)

    execution_context = ExecutionContext(1)
    axiom_evaluator = planning.lifted.AxiomEvaluator(first, execution_context)
    monitors = planning.lifted.MonitorProgram(first, execution_context)
    state_repository = planning.lifted.StateRepository(first)
    successor_generator = planning.lifted.SuccessorGenerator(first, execution_context)
    initial = state_repository.initial_node(axiom_evaluator)
    # The successor of each transition, generated and registered (a borrowed binding is valid only during its callback).
    successors: list[Node] = []

    def visit(successor: planning.lifted.deterministic.SuccessorBuilder) -> None:
        state_repository.find(successor)
        axiom_evaluator.extend(successor)
        successors.append(state_repository.insert(successor).node())

    planning.lifted.deterministic.Environment(
        successor_generator, state_repository, axiom_evaluator, monitors
    ).for_each_successor(initial, visit)
    assert successors

    assert len(first.fdr_context().variables()) > frozen
    assert len(second.fdr_context().variables()) == frozen
    assert len(formalism_task.fdr_context().variables()) == frozen
