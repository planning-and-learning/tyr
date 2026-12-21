# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Regenerate the brfs search-statistics fixtures.

Usage (from the repository root):
    python -m tests.support.generators.planning.algorithms.generate_brfs [CASE ...]
"""

from __future__ import annotations

from functools import partial
from pathlib import Path

from tests.support.generators.planning.algorithms.fixture_generation import (
    ROOT,
    ConfigSpec,
    TaskKind,
    generate_main,
    run_search_config,
    with_parallel,
)

FIXTURES: dict[TaskKind, Path] = {
    "ground": ROOT / "tests/support/data/planning/algorithms/ground/brfs.json",
    "lifted": ROOT / "tests/support/data/planning/algorithms/lifted/brfs.json",
}
CONFIGS: list[ConfigSpec] = with_parallel([(None, None, 1)])

if __name__ == "__main__":
    generate_main(Path(__file__).resolve(), FIXTURES, CONFIGS, partial(run_search_config, "brfs"))
