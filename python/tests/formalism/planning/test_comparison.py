# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import pytest

from pytyr import formalism
from pytyr.formalism import ObjectData, OptimizationDirection


def test_optimization_directions_are_distinct() -> None:
    assert OptimizationDirection.Minimize != OptimizationDirection.Maximize


def test_formalism_is_one_module() -> None:
    assert formalism.BooleanOperatorKind.Eq != formalism.BooleanOperatorKind.Ne


def test_object_data_comparison_uses_name_and_is_unhashable() -> None:
    ball = ObjectData("ball")
    room = ObjectData("room")

    assert ball == ObjectData("ball")
    assert ball < room
    assert ball <= room
    assert room > ball
    assert room >= ball

    with pytest.raises(TypeError):
        hash(ball)
