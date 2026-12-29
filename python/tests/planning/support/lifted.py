# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pypddl.formalism import ParserOptions
from pypddl_datasets import fetch_task

from pytyr import planning
from pytyr.formalism import Parser

Node = planning.lifted.UnextendedNodeBuilderView


UnextendedStateBuilderView = planning.lifted.UnextendedStateBuilderView
ExtendedStateBuilderView = planning.lifted.ExtendedStateBuilderView


GRIPPER = fetch_task("classical/tests/gripper/test-1.pddl")


def lifted_task() -> planning.lifted.Task:
    options = ParserOptions()
    parser = Parser(str(GRIPPER.domain_path), options)
    formalism_task = parser.parse_task(str(GRIPPER.task_path), options)
    return planning.lifted.Task(formalism_task)
