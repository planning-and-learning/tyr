# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Regenerate the astar (eager) search-statistics fixtures.

Usage (from the repository root):
    python -m tests.support.generators.planning.algorithms.generate_astar [CASE ...]
"""

from __future__ import annotations

from functools import partial
from pathlib import Path

from tests.support.generators.planning.algorithms.fixture_generation import (
    ROOT,
    SEARCH_CONFIGS,
    TaskKind,
    generate_main,
    run_search_config,
)

FIXTURES: dict[TaskKind, Path] = {
    "ground": ROOT / "tests/support/data/planning/algorithms/ground/astar.json",
    "lifted": ROOT / "tests/support/data/planning/algorithms/lifted/astar.json",
}

if __name__ == "__main__":
    generate_main(Path(__file__).resolve(), FIXTURES, SEARCH_CONFIGS, partial(run_search_config, "astar_eager"))
