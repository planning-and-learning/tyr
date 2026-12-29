# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import gc
from pathlib import Path
from types import ModuleType

from pypddl.formalism import ParserOptions
from python.tests.planning.support.components import make_components_ground, make_components_lifted, make_gripper_tasks

from pytyr import formalism, planning

TASKS = Path(__file__).resolve().parents[4] / "tests/support/data/planning/tasks"


def _check_state_reads_ground(task: planning.ground.Task) -> None:
    state_repository, axiom_evaluator, _ = make_components_ground(task)
    state = state_repository.initial_state()

    static_atoms = state.static_atoms()

    assert len(static_atoms) == 12
    assert static_atoms == state.static_atoms()
    assert len(state.fluent_facts()) == 5
    fluent_atoms = state.fluent_atoms()
    assert len(fluent_atoms) == 5
    assert all(state.test(atom) for atom in fluent_atoms)
    assert len(axiom_evaluator.extend(state).derived_atoms()) == 0
    assert len(state.static_fterm_values()) == 0
    assert len(state.fluent_fterm_values()) == 0

    static_atoms = state.static_atoms()
    del state
    gc.collect()
    assert len(static_atoms) == 12


def _check_state_reads_lifted(task: planning.lifted.Task) -> None:
    state_repository, axiom_evaluator, _ = make_components_lifted(task)
    state = state_repository.initial_state()

    static_atoms = state.static_atoms()

    assert len(static_atoms) == 12
    assert static_atoms == state.static_atoms()
    assert len(state.fluent_facts()) == 5
    fluent_atoms = state.fluent_atoms()
    assert len(fluent_atoms) == 5
    assert all(state.test(atom) for atom in fluent_atoms)
    assert len(axiom_evaluator.extend(state).derived_atoms()) == 0
    assert len(state.static_fterm_values()) == 0
    assert len(state.fluent_fterm_values()) == 0

    static_atoms = state.static_atoms()
    del state
    gc.collect()
    assert len(static_atoms) == 12


def _check_packed_state_roundtrip_ground(task: planning.ground.Task) -> None:
    state_repository, _, successor_generator = make_components_ground(task)
    state = state_repository.initial_state()
    state_index = state.pack().index()
    state_text = str(state)
    packed = state.pack()

    assert type(packed) is planning.ground.UnextendedState
    assert packed.index().value == state_index.value
    assert packed.context() == state_repository
    assert packed.unpack() == state
    assert packed == state.pack()
    assert hash(packed) == hash(state.pack())

    del state, state_repository, successor_generator
    gc.collect()

    unpacked = packed.unpack()
    assert type(unpacked) is planning.ground.SharedUnextendedStateBuilderView
    assert unpacked.index() == unpacked.pack().index() == state_index
    assert str(unpacked) == state_text
    assert unpacked.pack() == packed

    del packed
    gc.collect()
    assert str(unpacked) == state_text


def _check_packed_state_roundtrip_lifted(task: planning.lifted.Task) -> None:
    state_repository, _, successor_generator = make_components_lifted(task)
    state = state_repository.initial_state()
    state_index = state.pack().index()
    state_text = str(state)
    packed = state.pack()

    assert type(packed) is planning.lifted.UnextendedState
    assert packed.index().value == state_index.value
    assert packed.context() == state_repository
    assert packed.unpack() == state
    assert packed == state.pack()
    assert hash(packed) == hash(state.pack())

    del state, state_repository, successor_generator
    gc.collect()

    unpacked = packed.unpack()
    assert type(unpacked) is planning.lifted.SharedUnextendedStateBuilderView
    assert unpacked.index() == unpacked.pack().index() == state_index
    assert str(unpacked) == state_text
    assert unpacked.pack() == packed

    del packed
    gc.collect()
    assert str(unpacked) == state_text


def _check_create_state_ground(task: planning.ground.Task) -> None:
    state_repository, _, _ = make_components_ground(task)

    assert state_repository.num_states() == 0
    assert state_repository.memory_usage() >= 0

    initial_state = state_repository.initial_state()
    recreated_state = state_repository.create_state(
        list(initial_state.fluent_facts()),
        list(initial_state.fluent_fterm_values()),
    )
    value_recreated_state = state_repository.create_state(
        [formalism.FDRFactFluentData(fact.variable().index(), fact.value()) for fact in initial_state.fluent_facts()],
        [(fterm.index(), value) for fterm, value in initial_state.fluent_fterm_values()],
    )

    registered_state = state_repository.registered_state(initial_state.pack().index())

    assert registered_state == initial_state
    assert registered_state.pack().index() == initial_state.pack().index()
    assert recreated_state == initial_state
    assert recreated_state.pack().index() == initial_state.pack().index()
    assert value_recreated_state == initial_state
    assert value_recreated_state.pack().index() == initial_state.pack().index()
    assert state_repository.num_states() == 1


def _check_create_state_lifted(task: planning.lifted.Task) -> None:
    state_repository, _, _ = make_components_lifted(task)

    assert state_repository.num_states() == 0
    assert state_repository.memory_usage() >= 0

    initial_state = state_repository.initial_state()
    recreated_state = state_repository.create_state(
        list(initial_state.fluent_facts()),
        list(initial_state.fluent_fterm_values()),
    )
    value_recreated_state = state_repository.create_state(
        [formalism.FDRFactFluentData(fact.variable().index(), fact.value()) for fact in initial_state.fluent_facts()],
        [(fterm.index(), value) for fterm, value in initial_state.fluent_fterm_values()],
    )

    registered_state = state_repository.registered_state(initial_state.pack().index())

    assert registered_state == initial_state
    assert registered_state.pack().index() == initial_state.pack().index()
    assert recreated_state == initial_state
    assert recreated_state.pack().index() == initial_state.pack().index()
    assert value_recreated_state == initial_state
    assert value_recreated_state.pack().index() == initial_state.pack().index()
    assert state_repository.num_states() == 1


def _check_extended_state(module: ModuleType, task: planning.ground.Task | planning.lifted.Task) -> None:
    axiom_evaluator = module.AxiomEvaluator(task)
    state = module.StateRepository(task).initial_state()
    extended = axiom_evaluator.extend(state)

    assert type(extended) is module.OwnedExtendedStateBuilderView
    assert extended.unextended() == state
    assert extended.fluent_atoms() == state.fluent_atoms()
    derived = extended.derived_atoms()
    assert derived
    assert all(extended.test(atom) for atom in derived)
    assert extended == axiom_evaluator.extend(state)
    assert not hasattr(state, "derived_atoms")

    # It keeps the state it extends, and outlives the evaluator.
    text = str(extended)
    del state, axiom_evaluator
    gc.collect()
    assert str(extended) == text
    assert extended.derived_atoms() == derived


def test_an_extended_state_adds_the_derived_atoms() -> None:
    options = ParserOptions()
    parser = formalism.Parser(str(TASKS / "serialization/domain.pddl"), options)
    lifted_task = planning.lifted.Task(parser.parse_task(str(TASKS / "serialization/serialization-1.pddl"), options))
    _check_extended_state(planning.lifted, lifted_task)
    _check_extended_state(planning.ground, lifted_task.instantiate_ground_task().task)


def test_state_repository_create_state_uses_plural_fluent_facts_argument() -> None:
    docstring = planning.ground.StateRepository.create_state.__doc__ or ""

    assert "fluent_facts" in docstring
    assert "fluent_fact:" not in docstring


def test_state_get_names_its_parameter() -> None:
    docstring = planning.ground.SharedUnextendedStateBuilderView.get.__doc__ or ""

    assert "view" in docstring
    assert "index" in docstring


def test_state_reads_return_lists() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_state_reads_ground(ground_task)
    _check_state_reads_lifted(lifted_task)


def test_packed_state_roundtrip_retains_repository() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_packed_state_roundtrip_ground(ground_task)
    _check_packed_state_roundtrip_lifted(lifted_task)


def test_state_repository_create_state_accepts_state_iterables() -> None:
    ground_task, lifted_task = make_gripper_tasks()
    _check_create_state_ground(ground_task)
    _check_create_state_lifted(lifted_task)


def test_state_views_from_independent_repository_factories_use_distinct_storage_identity() -> None:
    ground_task, lifted_task = make_gripper_tasks()

    for task_module, task in (
        (planning.ground, ground_task),
        (planning.lifted, lifted_task),
    ):
        first_repository = task_module.StateRepository(task)
        second_repository = task_module.StateRepository(task)

        first_state = first_repository.initial_state()
        second_state = second_repository.initial_state()

        assert first_repository.worker_index() == 0
        assert second_repository.worker_index() == 0
        assert first_state.pack().index() == second_state.pack().index()
        assert first_state != second_state
        assert len({first_state, second_state}) == 2
        assert first_state.pack().index() == second_state.pack().index()
        assert first_state.pack() != second_state.pack()
        assert len({first_state.pack(), second_state.pack()}) == 2
