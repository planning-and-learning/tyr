# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: GPL-3.0-or-later

from python.tests.planning.support.ground import ground_task
from python.tests.planning.support.lifted import lifted_task

from pytyr import datalog, planning


def test_ground_programs_are_built_from_a_ground_task() -> None:
    task = ground_task().get_formalism_task()

    assert type(planning.ground.AxiomEvaluatorProgram(task).get_datalog_program()) is datalog.ground.Program
    assert type(planning.ground.RPGProgram(task).get_datalog_program()) is datalog.ground.Program


def test_lifted_programs_are_built_from_a_lifted_task() -> None:
    task = lifted_task().get_formalism_task()

    assert type(planning.lifted.AxiomEvaluatorProgram(task).get_datalog_program()) is datalog.lifted.Program
    assert type(planning.lifted.RPGProgram(task).get_datalog_program()) is datalog.lifted.Program
