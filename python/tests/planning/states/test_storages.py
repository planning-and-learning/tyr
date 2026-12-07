# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from python.tests.planning.support.components import make_components_ground, make_gripper_tasks

from pytyr import planning


def test_a_stored_states_storage_reads_as_its_builders() -> None:
    ground_task, _ = make_gripper_tasks()
    state_repository, axiom_evaluator, _ = make_components_ground(ground_task)
    built = state_repository.initial_node(axiom_evaluator).state()
    assert isinstance(built, planning.ground.StateBuilderView)
    # A stored state's storages are decoded per read: their single values (get), not ranges (facts: its unpack()).
    stored = built.pack().fact_storage()
    assert isinstance(stored, planning.ground.FactStorage)
    storage = built.fact_storage()
    assert isinstance(storage, planning.ground.FactStorageBuilderView)
    facts = storage.facts()
    assert facts
    assert stored.num_variables() == storage.num_variables()
    assert all(stored.get(fact.variable) == fact.value for fact in facts)
