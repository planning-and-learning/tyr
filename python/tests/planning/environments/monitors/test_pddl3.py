# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pathlib import Path

import pytest
from pypddl.formalism import ParserOptions

from pytyr.formalism import Parser

TASKS = Path(__file__).resolve().parents[5] / "tests/support/data/planning/tasks"


@pytest.mark.parametrize(
    ("domain", "problem"),
    [("domain_basic.pddl", "basic-1.pddl"), ("domain_trajectory.pddl", "trajectory-1.pddl")],
)
def test_pddl3_constraints_and_preferences_are_rejected(domain: str, problem: str) -> None:
    """tyr does not support PDDL 3's formulas over the state trajectory and preferences: a task with them is rejected."""
    options = ParserOptions()
    with pytest.raises(ValueError, match="PDDL 3"):
        Parser(str(TASKS / "pddl3" / domain), options).parse_task(str(TASKS / "pddl3" / problem), options)
