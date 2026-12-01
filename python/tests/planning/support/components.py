# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from collections.abc import Callable, Sequence
from types import ModuleType
from typing import overload

from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task
from pyyggdrasil.execution import ExecutionContext

from pytyr import formalism, planning
from pytyr.formalism import Parser

GroundNode = planning.ground.Node | planning.ground.NodeBuilderView | planning.ground.NodeRecordView


LiftedNode = planning.lifted.Node | planning.lifted.NodeBuilderView | planning.lifted.NodeRecordView


GroundLabel = planning.ground.Transition | planning.ground.TransitionBuilderView | planning.ground.TransitionRecordView


LiftedLabel = planning.lifted.Transition | planning.lifted.TransitionBuilderView | planning.lifted.TransitionRecordView


GroundLabeledNode = (
    planning.ground.deterministic.OwnedLabeledNodeBuilderView | planning.ground.deterministic.LabeledNodeBuilderView
)


LiftedLabeledNode = (
    planning.lifted.deterministic.OwnedLabeledNodeBuilderView | planning.lifted.deterministic.LabeledNodeBuilderView
)


GRIPPER = fetch_task("classical/tests/gripper/test-1.pddl")


# A labeled node of any form: stored, a builder's or a record's (a plan's steps are read as one of these).
GroundAnyLabeledNode = (
    planning.ground.deterministic.LabeledNode
    | planning.ground.deterministic.LabeledNodeBuilderView
    | planning.ground.deterministic.LabeledNodeRecordView
)
LiftedAnyLabeledNode = (
    planning.lifted.deterministic.LabeledNode
    | planning.lifted.deterministic.LabeledNodeBuilderView
    | planning.lifted.deterministic.LabeledNodeRecordView
)


@overload
def node_of(labeled: GroundAnyLabeledNode) -> planning.ground.SharedNodeBuilderView: ...


@overload
def node_of(labeled: LiftedAnyLabeledNode) -> planning.lifted.SharedNodeBuilderView: ...


def node_of(
    labeled: GroundAnyLabeledNode | LiftedAnyLabeledNode,
) -> planning.ground.SharedNodeBuilderView | planning.lifted.SharedNodeBuilderView:
    """A labeled node's node, unpacked: its forms (stored, a builder's, a record's) read as one."""
    return labeled.node().unpack()


def label_of(labeled: GroundLabeledNode | LiftedLabeledNode) -> planning.TransitionIndex:
    """A labeled node's label, by its key: the stored transition that reached it."""
    return labeled.pack().label


class GroundSuccessors:
    """Ground successors composed as a caller does, in the deterministic environment over the services.

    Each successor is looked up, closed under the axioms, checked and interned (find, extend, applicable, insert), its
    label a stored transition.
    """

    def __init__(
        self,
        generator: planning.ground.SuccessorGenerator,
        repository: planning.ground.StateRepository,
        axiom_evaluator: planning.ground.AxiomEvaluator,
        monitors: planning.ground.MonitorProgram,
    ) -> None:
        """Compose over a generator, its state repository, axiom evaluator and monitor program."""
        self.generator = generator
        self.repository = repository
        self.axiom_evaluator = axiom_evaluator
        self.monitors = monitors
        self.environment = planning.ground.deterministic.Environment(generator, repository, axiom_evaluator, monitors)

    def initial_node(self) -> GroundNode:
        """The initial node."""
        return self.repository.initial_node(self.axiom_evaluator)

    def register(self, successor: planning.ground.deterministic.SuccessorBuilder) -> GroundLabeledNode | None:
        """The labeled node of a successor, or None where it cannot happen.

        The lookup, the axiom step unless it was found, interning.
        """
        self.repository.find(successor)
        self.axiom_evaluator.extend(successor)
        if not self.generator.applicable(successor, self.monitors):
            return None
        return self.repository.insert(successor)

    def successor_node(
        self, node: GroundNode, transition: GroundLabel | planning.ground.TransitionLabel
    ) -> planning.ground.SharedNodeBuilderView:
        """The successor of node by a transition (stored, or a label), registered."""
        successor = self.environment.successor(node, transition)
        assert successor is not None
        labeled = self.register(successor)
        assert labeled is not None
        return labeled.node().unpack()

    def for_each_labeled_successor_node(
        self,
        node: GroundNode,
        callback: Callable[[GroundLabeledNode], bool],
        action: formalism.ActionVariantLifted | None = None,
    ) -> bool:
        """Visit node's successors labeled by their stored transitions until callback returns False."""

        def visit(successor: planning.ground.deterministic.SuccessorBuilder) -> bool:
            labeled = self.register(successor)
            return True if labeled is None else callback(labeled)

        return self.environment.for_each_successor(node, visit, action=action)

    def for_each_successor_node(
        self,
        node: GroundNode,
        callback: Callable[[planning.ground.SharedNodeBuilderView], bool],
        action: formalism.ActionVariantLifted | None = None,
    ) -> bool:
        """Visit node's successors (unpacked) until callback returns False."""
        return self.for_each_labeled_successor_node(
            node, lambda labeled: callback(labeled.node().unpack()), action=action
        )

    def successor_nodes(
        self, node: GroundNode, action: formalism.ActionVariantLifted | None = None
    ) -> list[planning.ground.SharedNodeBuilderView]:
        """Node's successors, unpacked."""
        result: list[planning.ground.SharedNodeBuilderView] = []
        self.for_each_successor_node(node, lambda successor: result.append(successor) or True, action=action)
        return result

    def labeled_successor_nodes(
        self, node: GroundNode, action: formalism.ActionVariantLifted | None = None
    ) -> list[GroundLabeledNode]:
        """Node's successors labeled by their stored transitions."""
        result: list[GroundLabeledNode] = []
        self.for_each_labeled_successor_node(node, lambda successor: result.append(successor) or True, action=action)
        return result

    def applicable_transitions(
        self, node: GroundNode, action: formalism.ActionVariantLifted | None = None
    ) -> list[planning.ground.Transition]:
        """Node's applicable transitions, stored."""
        result: list[planning.ground.Transition] = []

        # Labels only: arrange sees every transition's label and has none generated.
        def collect(labels: Sequence[planning.ground.TransitionLabel]) -> list[int]:
            result.extend(self.repository.insert(label) for label in labels)
            return []

        self.environment.for_each_successor(node, lambda _successor: None, action=action, arrange=collect)
        return result


class LiftedSuccessors:
    """Lifted successors composed as a caller does, in the deterministic environment over the services.

    Each successor is looked up, closed under the axioms, checked and interned (find, extend, applicable, insert), its
    label a stored transition.
    """

    def __init__(
        self,
        generator: planning.lifted.SuccessorGenerator,
        repository: planning.lifted.StateRepository,
        axiom_evaluator: planning.lifted.AxiomEvaluator,
        monitors: planning.lifted.MonitorProgram,
    ) -> None:
        """Compose over a generator, its state repository, axiom evaluator and monitor program."""
        self.generator = generator
        self.repository = repository
        self.axiom_evaluator = axiom_evaluator
        self.monitors = monitors
        self.environment = planning.lifted.deterministic.Environment(generator, repository, axiom_evaluator, monitors)

    def initial_node(self) -> LiftedNode:
        """The initial node."""
        return self.repository.initial_node(self.axiom_evaluator)

    def register(self, successor: planning.lifted.deterministic.SuccessorBuilder) -> LiftedLabeledNode | None:
        """The labeled node of a successor, or None where it cannot happen.

        The lookup, the axiom step unless it was found, interning.
        """
        self.repository.find(successor)
        self.axiom_evaluator.extend(successor)
        if not self.generator.applicable(successor, self.monitors):
            return None
        return self.repository.insert(successor)

    def successor_node(
        self, node: LiftedNode, transition: LiftedLabel | planning.lifted.TransitionLabel
    ) -> planning.lifted.SharedNodeBuilderView:
        """The successor of node by a transition (stored, or a label), registered."""
        successor = self.environment.successor(node, transition)
        assert successor is not None
        labeled = self.register(successor)
        assert labeled is not None
        return labeled.node().unpack()

    def for_each_labeled_successor_node(
        self,
        node: LiftedNode,
        callback: Callable[[LiftedLabeledNode], bool],
        action: formalism.ActionVariantLifted | None = None,
    ) -> bool:
        """Visit node's successors labeled by their stored transitions until callback returns False."""

        def visit(successor: planning.lifted.deterministic.SuccessorBuilder) -> bool:
            labeled = self.register(successor)
            return True if labeled is None else callback(labeled)

        return self.environment.for_each_successor(node, visit, action=action)

    def for_each_successor_node(
        self,
        node: LiftedNode,
        callback: Callable[[planning.lifted.SharedNodeBuilderView], bool],
        action: formalism.ActionVariantLifted | None = None,
    ) -> bool:
        """Visit node's successors (unpacked) until callback returns False."""
        return self.for_each_labeled_successor_node(
            node, lambda labeled: callback(labeled.node().unpack()), action=action
        )

    def successor_nodes(
        self, node: LiftedNode, action: formalism.ActionVariantLifted | None = None
    ) -> list[planning.lifted.SharedNodeBuilderView]:
        """Node's successors, unpacked."""
        result: list[planning.lifted.SharedNodeBuilderView] = []
        self.for_each_successor_node(node, lambda successor: result.append(successor) or True, action=action)
        return result

    def labeled_successor_nodes(
        self, node: LiftedNode, action: formalism.ActionVariantLifted | None = None
    ) -> list[LiftedLabeledNode]:
        """Node's successors labeled by their stored transitions."""
        result: list[LiftedLabeledNode] = []
        self.for_each_labeled_successor_node(node, lambda successor: result.append(successor) or True, action=action)
        return result

    def applicable_transitions(
        self, node: LiftedNode, action: formalism.ActionVariantLifted | None = None
    ) -> list[planning.lifted.Transition]:
        """Node's applicable transitions, stored."""
        result: list[planning.lifted.Transition] = []

        # Labels only: arrange sees every transition's label and has none generated.
        def collect(labels: Sequence[planning.lifted.TransitionLabel]) -> list[int]:
            result.extend(self.repository.insert(label) for label in labels)
            return []

        self.environment.for_each_successor(node, lambda _successor: None, action=action, arrange=collect)
        return result


def algorithm_bindings(task_module: ModuleType, name: str) -> ModuleType:
    """The bindings of algorithm `name` on the tasks of `task_module` (ground or lifted)."""
    return getattr(task_module.deterministic, name)


def make_gripper_tasks() -> tuple[planning.ground.Task, planning.lifted.Task]:
    parser_options = ParserOptions()
    parser = Parser(str(GRIPPER.domain_path), parser_options)
    formalism_task = parser.parse_task(
        str(GRIPPER.task_path),
        parser_options,
    )

    lifted_task = planning.lifted.Task(formalism_task)
    result = lifted_task.instantiate_ground_task(
        ExecutionContext(1),
        planning.lifted.GroundTaskInstantiationOptions(),
    )

    return result.task, lifted_task


def make_components_ground(
    task: planning.ground.Task, *, concurrent: bool = False
) -> tuple[
    planning.ground.StateRepository,
    planning.ground.AxiomEvaluator,
    planning.ground.MonitorProgram,
    planning.ground.SuccessorGenerator,
]:
    execution_context = ExecutionContext(1)
    axiom_evaluator = planning.ground.AxiomEvaluator(task, execution_context)
    monitors = planning.ground.MonitorProgram(task, execution_context)
    state_repository = planning.ground.StateRepository(task, concurrent=concurrent)
    successor_generator = planning.ground.SuccessorGenerator(task, execution_context)
    return state_repository, axiom_evaluator, monitors, successor_generator


def make_components_lifted(
    task: planning.lifted.Task, *, concurrent: bool = False
) -> tuple[
    planning.lifted.StateRepository,
    planning.lifted.AxiomEvaluator,
    planning.lifted.MonitorProgram,
    planning.lifted.SuccessorGenerator,
]:
    execution_context = ExecutionContext(1)
    axiom_evaluator = planning.lifted.AxiomEvaluator(task, execution_context)
    monitors = planning.lifted.MonitorProgram(task, execution_context)
    state_repository = planning.lifted.StateRepository(task, concurrent=concurrent)
    successor_generator = planning.lifted.SuccessorGenerator(task, execution_context)
    return state_repository, axiom_evaluator, monitors, successor_generator
