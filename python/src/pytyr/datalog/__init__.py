# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only
"""Datalog programs and their evaluation."""

# Import all classes for better IDE support

from pytyr._pytyr.datalog import (
    BaseAnnotation,
    FluentFactSets,
    GroundQueueStatistics,
    MaxMinCostAnnotationPolicy,
    MaxTerminationPolicy,
    NoAnnotationPolicy,
    NoTerminationPolicy,
    ProgramStatistics,
    RuleCostPolicy,
    StaticFactSets,
    SumMinCostAnnotationPolicy,
    SumTerminationPolicy,
)
from pytyr.datalog import (
    ground,
    lifted,
)
