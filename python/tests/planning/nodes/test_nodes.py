# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import gc

import pytest
from python.tests.planning.support.components import (
    GroundSuccessors,
    LiftedSuccessors,
    make_components_ground,
    make_components_lifted,
    make_gripper_tasks,
    node_of,
)

from pytyr import planning


def _check_packed_nodes_ground(task: planning.ground.Task) -> None:
    state_repository, axiom_evaluator, monitors, successor_generator = make_components_ground(task)
    successors = GroundSuccessors(successor_generator, state_repository, axiom_evaluator, monitors)
    initial_node = successors.initial_node()
    successor = successors.labeled_successor_nodes(initial_node)[0]
    record = planning.ground.NodeData(
        successor.node().state().unpack().pack().index(), 17.5, 17.5, 0.0, metric_fixed=True
    )
    node = record.view(state_repository)
    labeled = planning.ground.deterministic.LabeledNodeBuilder(label=successor.label(), node=record).view(
        state_repository
    )
    state_text = str(node.state())
    label_text = str(labeled.label())
    packed = record
    packed_labeled = labeled.pack()

    assert type(packed) is planning.ground.NodeData
    assert packed.metric == 17.5
    assert packed == planning.ground.NodeData(node.state().unpack().pack().index(), 17.5, 17.5, 0.0, metric_fixed=True)
    assert packed.view(state_repository) == node
    assert type(packed_labeled) is planning.ground.deterministic.LabeledNodeData
    # A labeled node's record names its node by its key: a built node not interned has none.
    assert packed_labeled.node.is_none()
    assert repr(packed) == str(packed)
    assert repr(packed_labeled) == str(packed_labeled)
    plan = planning.ground.deterministic.PlanBuilder(start_node=initial_node, labeled_succ_nodes=[labeled]).view(
        state_repository
    )

    del (
        initial_node,
        successor,
        successors,
        node,
        record,
        labeled,
        state_repository,
        axiom_evaluator,
        successor_generator,
    )
    gc.collect()

    step = plan.labeled_succ_nodes()[0]
    assert type(step) is planning.ground.deterministic.LabeledNodeBuilderView
    assert step.node().metric() == 17.5
    assert str(step.node().state()) == state_text
    assert str(step.label()) == label_text


def _check_packed_nodes_lifted(task: planning.lifted.Task) -> None:
    state_repository, axiom_evaluator, monitors, successor_generator = make_components_lifted(task)
    successors = LiftedSuccessors(successor_generator, state_repository, axiom_evaluator, monitors)
    initial_node = successors.initial_node()
    successor = successors.labeled_successor_nodes(initial_node)[0]
    record = planning.lifted.NodeData(
        successor.node().state().unpack().pack().index(), 17.5, 17.5, 0.0, metric_fixed=True
    )
    node = record.view(state_repository)
    labeled = planning.lifted.deterministic.LabeledNodeBuilder(label=successor.label(), node=record).view(
        state_repository
    )
    state_text = str(node.state())
    label_text = str(labeled.label())
    packed = record
    packed_labeled = labeled.pack()

    assert type(packed) is planning.lifted.NodeData
    assert packed.metric == 17.5
    assert packed == planning.lifted.NodeData(node.state().unpack().pack().index(), 17.5, 17.5, 0.0, metric_fixed=True)
    assert packed.view(state_repository) == node
    assert type(packed_labeled) is planning.lifted.deterministic.LabeledNodeData
    # A labeled node's record names its node by its key: a built node not interned has none.
    assert packed_labeled.node.is_none()
    assert repr(packed) == str(packed)
    assert repr(packed_labeled) == str(packed_labeled)
    plan = planning.lifted.deterministic.PlanBuilder(start_node=initial_node, labeled_succ_nodes=[labeled]).view(
        state_repository
    )

    del (
        initial_node,
        successor,
        successors,
        node,
        record,
        labeled,
        state_repository,
        axiom_evaluator,
        successor_generator,
    )
    gc.collect()

    step = plan.labeled_succ_nodes()[0]
    assert type(step) is planning.lifted.deterministic.LabeledNodeBuilderView
    assert step.node().metric() == 17.5
    assert str(step.node().state()) == state_text
    assert str(step.label()) == label_text


def _check_packed_node_keeps_its_state_repository_alive_ground(task: planning.ground.Task) -> None:
    state_repository, axiom_evaluator, monitors, successor_generator = make_components_ground(task)
    initial_node = GroundSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).initial_node()
    plan = planning.ground.deterministic.PlanBuilder(start_node=initial_node, labeled_succ_nodes=[]).view(
        state_repository
    )
    state_text = str(initial_node.state())
    del initial_node, state_repository, axiom_evaluator, successor_generator
    gc.collect()

    assert str(plan.start_node().state()) == state_text


def _check_packed_node_keeps_its_state_repository_alive_lifted(task: planning.lifted.Task) -> None:
    state_repository, axiom_evaluator, monitors, successor_generator = make_components_lifted(task)
    initial_node = LiftedSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).initial_node()
    plan = planning.lifted.deterministic.PlanBuilder(start_node=initial_node, labeled_succ_nodes=[]).view(
        state_repository
    )
    state_text = str(initial_node.state())
    del initial_node, state_repository, axiom_evaluator, successor_generator
    gc.collect()

    assert str(plan.start_node().state()) == state_text


def _first_successor_label_ground(task: planning.ground.Task, *, packed: bool) -> tuple[object, str]:
    state_repository, axiom_evaluator, monitors, successor_generator = make_components_ground(task)
    initial_node = GroundSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).initial_node()
    labeled = GroundSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).labeled_successor_nodes(
        initial_node
    )[0]
    plan = planning.ground.deterministic.PlanBuilder(start_node=initial_node, labeled_succ_nodes=[labeled]).view(
        state_repository
    )
    label = (plan.labeled_succ_nodes()[0] if packed else labeled).label()
    return label, str(label)


def _first_successor_label_lifted(task: planning.lifted.Task, *, packed: bool) -> tuple[object, str]:
    state_repository, axiom_evaluator, monitors, successor_generator = make_components_lifted(task)
    initial_node = LiftedSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).initial_node()
    labeled = LiftedSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).labeled_successor_nodes(
        initial_node
    )[0]
    plan = planning.lifted.deterministic.PlanBuilder(start_node=initial_node, labeled_succ_nodes=[labeled]).view(
        state_repository
    )
    label = (plan.labeled_succ_nodes()[0] if packed else labeled).label()
    return label, str(label)


def _check_node_equality_and_hash_ground(task: planning.ground.Task) -> None:
    state_repository, axiom_evaluator, monitors, _ = make_components_ground(task)
    state = state_repository.initial_state(axiom_evaluator)

    first_node = planning.ground.NodeData(state.pack().index(), 1.0, 1.0, 0.0, metric_fixed=True).view(state_repository)
    second_node = planning.ground.NodeData(state.pack().index(), 1.0, 1.0, 0.0, metric_fixed=True).view(
        state_repository
    )
    different_metric_node = planning.ground.NodeData(state.pack().index(), 2.0, 2.0, 0.0, metric_fixed=True).view(
        state_repository
    )

    assert first_node == second_node
    assert hash(first_node) == hash(second_node)
    assert first_node != different_metric_node


def _check_node_equality_and_hash_lifted(task: planning.lifted.Task) -> None:
    state_repository, axiom_evaluator, monitors, _ = make_components_lifted(task)
    state = state_repository.initial_state(axiom_evaluator)

    first_node = planning.lifted.NodeData(state.pack().index(), 1.0, 1.0, 0.0, metric_fixed=True).view(state_repository)
    second_node = planning.lifted.NodeData(state.pack().index(), 1.0, 1.0, 0.0, metric_fixed=True).view(
        state_repository
    )
    different_metric_node = planning.lifted.NodeData(state.pack().index(), 2.0, 2.0, 0.0, metric_fixed=True).view(
        state_repository
    )

    assert first_node == second_node
    assert hash(first_node) == hash(second_node)
    assert first_node != different_metric_node


def _check_labeled_node_plan_construction_ground(task: planning.ground.Task) -> None:
    state_repository, axiom_evaluator, monitors, successor_generator = make_components_ground(task)
    start_node = GroundSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).initial_node()
    labeled_successor_nodes = GroundSuccessors(
        successor_generator, state_repository, axiom_evaluator, monitors
    ).labeled_successor_nodes(start_node)

    assert labeled_successor_nodes
    first_labeled_successor = labeled_successor_nodes[0]
    assert type(first_labeled_successor.label()) is planning.ground.Transition
    label = first_labeled_successor.label()
    assert GroundSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).successor_node(
        start_node, label
    ) == node_of(first_labeled_successor)

    labeled_node = planning.ground.deterministic.LabeledNodeBuilder(
        label=label,
        node=node_of(first_labeled_successor),
    ).view(state_repository)
    plan = planning.ground.deterministic.PlanBuilder(start_node=start_node, labeled_succ_nodes=[labeled_node]).view(
        state_repository
    )

    assert plan.length() == 1
    assert not plan.empty()
    assert plan.cost() == node_of(labeled_node).metric()
    assert plan.start_node().state().unpack().pack() == start_node.state().unpack().pack()
    assert str(plan.labeled_succ_nodes()[0].label()) == str(labeled_node.label())
    assert (
        node_of(plan.labeled_succ_nodes()[0]).state().unpack().pack() == node_of(labeled_node).state().unpack().pack()
    )


def _check_labeled_node_plan_construction_lifted(task: planning.lifted.Task) -> None:
    state_repository, axiom_evaluator, monitors, successor_generator = make_components_lifted(task)
    start_node = LiftedSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).initial_node()
    labeled_successor_nodes = LiftedSuccessors(
        successor_generator, state_repository, axiom_evaluator, monitors
    ).labeled_successor_nodes(start_node)

    assert labeled_successor_nodes
    first_labeled_successor = labeled_successor_nodes[0]
    assert type(first_labeled_successor.label()) is planning.lifted.Transition
    label = first_labeled_successor.label()
    assert LiftedSuccessors(successor_generator, state_repository, axiom_evaluator, monitors).successor_node(
        start_node, label
    ) == node_of(first_labeled_successor)

    labeled_node = planning.lifted.deterministic.LabeledNodeBuilder(
        label=label,
        node=node_of(first_labeled_successor),
    ).view(state_repository)
    plan = planning.lifted.deterministic.PlanBuilder(start_node=start_node, labeled_succ_nodes=[labeled_node]).view(
        state_repository
    )

    assert plan.length() == 1
    assert not plan.empty()
    assert plan.cost() == node_of(labeled_node).metric()
    assert plan.start_node().state().unpack().pack() == start_node.state().unpack().pack()
    assert str(plan.labeled_succ_nodes()[0].label()) == str(labeled_node.label())
    assert (
        node_of(plan.labeled_succ_nodes()[0]).state().unpack().pack() == node_of(labeled_node).state().unpack().pack()
    )


def test_packed_nodes_preserve_state_metric_and_label() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_packed_nodes_ground(ground_task)
    _check_packed_nodes_lifted(lifted_task)


def test_packed_node_keeps_its_state_repository_alive() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_packed_node_keeps_its_state_repository_alive_ground(ground_task)
    _check_packed_node_keeps_its_state_repository_alive_lifted(lifted_task)


@pytest.mark.parametrize("family", ["ground", "lifted"])
@pytest.mark.parametrize("packed", [False, True])
def test_labeled_node_label_keeps_owning_node_alive(family: str, packed: bool) -> None:
    def make_label() -> tuple[object, str]:
        ground_task, lifted_task = make_gripper_tasks()
        if family == "ground":
            return _first_successor_label_ground(ground_task, packed=packed)
        return _first_successor_label_lifted(lifted_task, packed=packed)

    label, expected = make_label()
    gc.collect()
    assert str(label) == expected


def test_node_python_equality_and_hash_follow_state_and_metric() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_node_equality_and_hash_ground(ground_task)
    _check_node_equality_and_hash_lifted(lifted_task)


def test_labeled_node_is_constructible_for_plan_construction() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_labeled_node_plan_construction_ground(ground_task)
    _check_labeled_node_plan_construction_lifted(lifted_task)
