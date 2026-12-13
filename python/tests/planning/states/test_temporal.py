# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task
from python.tests.planning.support.components import make_components_ground, make_gripper_tasks
from pyyggdrasil.execution import ExecutionContext

from pytyr import formalism, planning
from pytyr.formalism import Parser

ZENOTRAVEL = fetch_task("temporal/tests/ipc2002-zenotravel-time-simple-automatic/test-1.pddl")


def _temporal_ground_task() -> planning.ground.Task:
    options = ParserOptions()
    parser = Parser(str(ZENOTRAVEL.domain_path), options)
    lifted_task = planning.lifted.Task(parser.parse_task(str(ZENOTRAVEL.task_path), options))
    return lifted_task.instantiate_ground_task(
        ExecutionContext(1), planning.lifted.GroundTaskInstantiationOptions()
    ).task


def test_timepoint_is_a_number() -> None:
    timepoint = planning.Timepoint(3)
    assert int(timepoint) == 3
    assert timepoint.value == 3
    assert timepoint == planning.Timepoint(3)
    assert planning.Timepoint(2) < timepoint
    assert {timepoint, planning.Timepoint(3)} == {timepoint}


def test_a_state_symbol_repository_is_made_over_a_formalism_repository() -> None:
    ground_task, _ = make_gripper_tasks()
    symbols = planning.StateSymbolRepository(ground_task.repository())
    assert symbols.layer() >= 0


def test_renumbering_returns_the_numbers_it_kept() -> None:
    happening = planning.Happening()
    happening.reads.every_variable = True
    frontier = planning.FrontierBuilder()
    frontier.record(happening, planning.Timepoint(5))
    # Each timepoint the frontier refers to gets the next number, in the order first kept; a given mapping is extended.
    kept = frontier.renumber({planning.Timepoint(9): planning.Timepoint(0)})
    assert kept == {planning.Timepoint(9): planning.Timepoint(0), planning.Timepoint(5): planning.Timepoint(1)}


def test_a_happening_holds_what_it_reads_and_does() -> None:
    happening = planning.Happening()
    assert not happening.reads.every_variable
    happening.reads.every_variable = True
    assert happening.reads.every_variable
    assert not happening.effects.writes_any_variable()
    assert happening.effects.numerics() == []
    happening.clear()
    assert not happening.reads.every_variable


def test_a_timeline_orders_a_happening_and_its_frontier_records_it() -> None:
    happening = planning.Happening()
    happening.reads.every_variable = True
    now = planning.Timepoint(1)
    assert planning.TimelineBuilder().order(happening, now)
    frontier = planning.FrontierBuilder()
    frontier.record(happening, now)
    frontier.protect(happening, now)
    frontier.release(now)
    frontier.renumber({})


def _stored_timeline(state: planning.ground.State | planning.ground.StateBuilderView) -> planning.Timeline:
    """The timeline of `state` as stored: a node's state is its builder, stored (packed) first."""
    assert isinstance(state, planning.ground.StateBuilderView)
    return state.pack().timeline()


def test_a_stored_timeline_is_read_through_its_state_repository() -> None:
    state_repository, axiom_evaluator, successor_generator = make_components_ground(_temporal_ground_task())
    initial = state_repository.initial_node(axiom_evaluator)
    timeline = _stored_timeline(initial.state())
    assert timeline.context() is state_repository.state_symbol_repository()
    assert timeline.open() == []
    assert timeline.network().timepoints() == 1
    assert timeline.next_timed_literal() == planning.TimedLiteralPosition(0)
    assert timeline.due_timed_literals_end() == planning.TimedLiteralPosition(0)
    # A successor starts a durative action: its timeline holds it open, at a timepoint of its own.
    environment = planning.ground.deterministic.Environment(successor_generator, state_repository, axiom_evaluator)
    started = _stored_timeline(environment.successors(initial)[0].node().state())
    assert len(started.open()) == 1
    network = started.network()
    assert network.timepoints() == 2
    assert started != timeline
    # Its start is no earlier than the origin; the network admits its earliest times and not the start before them.
    start = planning.Timepoint(1)
    assert network.earliest_time(start) >= 0.0
    assert network.makespan() == network.earliest_time(start)
    assert network.admits([0.0, network.earliest_time(start)])
    assert not network.admits([0.0, -1.0])
    assert network.distance(planning.Timepoint(0), planning.Timepoint(0)) == formalism.Bound(0.0, strict=False)
