# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only
"""Datalog programs and their evaluation."""

# Import all classes for better IDE support

from pytyr._pytyr.datalog import (
    BaseAnnotation as BaseAnnotation,
    DerivedFactSets as DerivedFactSets,
    FluentFactSets as FluentFactSets,
    GroundQueueStatistics as GroundQueueStatistics,
    MaxMinCostAnnotationPolicy as MaxMinCostAnnotationPolicy,
    MaxTerminationPolicy as MaxTerminationPolicy,
    NoAnnotationPolicy as NoAnnotationPolicy,
    NoTerminationPolicy as NoTerminationPolicy,
    ProgramStatistics as ProgramStatistics,
    RuleCostPolicy as RuleCostPolicy,
    StaticFactSets as StaticFactSets,
    SumMinCostAnnotationPolicy as SumMinCostAnnotationPolicy,
    SumTerminationPolicy as SumTerminationPolicy,
    VertexData as VertexData,
)
from pytyr.datalog import (
    ground as ground,
    lifted as lifted,
)
