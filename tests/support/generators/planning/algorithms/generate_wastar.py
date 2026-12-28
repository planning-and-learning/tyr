# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Regenerate the weighted astar (eager) search-statistics fixtures.

The weight is the fixture's. Few configurations: the search is that of generate_astar.

Usage (from the repository root):
    python -m tests.support.generators.planning.algorithms.generate_wastar [CASE ...]
"""

from __future__ import annotations

from functools import partial
from pathlib import Path

from tests.support.generators.planning.algorithms.fixture_generation import (
    LANDMARK_COUNT_CONFIG,
    ROOT,
    ConfigSpec,
    TaskKind,
    generate_main,
    run_search_config,
)

FIXTURES: dict[TaskKind, Path] = {
    "ground": ROOT / "tests/support/data/planning/algorithms/ground/wastar.json",
    "lifted": ROOT / "tests/support/data/planning/algorithms/lifted/wastar.json",
}
CONFIGS: list[ConfigSpec] = [("hff", "unit", 1), LANDMARK_COUNT_CONFIG]

if __name__ == "__main__":
    generate_main(Path(__file__).resolve(), FIXTURES, CONFIGS, partial(run_search_config, "astar_eager"))
