# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Regenerate the gbfs (lazy) search-statistics fixtures.

Usage (from the repository root):
    python -m tests.support.generators.planning.algorithms.generate_gbfs [CASE ...]
"""

from __future__ import annotations

from functools import partial
from pathlib import Path

from tests.support.generators.planning.algorithms.fixture_generation import (
    LANDMARK_COUNT_CONFIG,
    ROOT,
    SEARCH_CONFIGS,
    TaskKind,
    generate_main,
    run_search_config,
)

FIXTURES: dict[TaskKind, Path] = {
    "ground": ROOT / "tests/support/data/planning/algorithms/ground/gbfs.json",
    "lifted": ROOT / "tests/support/data/planning/algorithms/lifted/gbfs.json",
}

if __name__ == "__main__":
    generate_main(
        Path(__file__).resolve(),
        FIXTURES,
        [*SEARCH_CONFIGS, LANDMARK_COUNT_CONFIG],
        partial(run_search_config, "gbfs_lazy"),
    )
