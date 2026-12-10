# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Regenerate rpg_add heuristic fixtures.

Usage (from the repository root):
    python -m tests.support.generators.planning.heuristics.generate_rpg_add [CASE ...]
"""

from __future__ import annotations

from pathlib import Path

from tests.support.generators.planning.heuristics.fixture_generation import (
    ROOT,
    TaskKind,
    generate_main,
)

FIXTURES: dict[TaskKind, Path] = {
    "ground": ROOT / "tests/support/data/planning/heuristics/ground/rpg_add.json",
    "lifted": ROOT / "tests/support/data/planning/heuristics/lifted/rpg_add.json",
}

if __name__ == "__main__":
    generate_main(FIXTURES, "rpg_add")
