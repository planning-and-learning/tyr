# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pytyr import planning


def test_heuristics_without_a_relaxed_plan_return_none() -> None:
    for task_module in (planning.ground, planning.lifted):
        assert task_module.BlindHeuristic().relaxed_plan() is None
