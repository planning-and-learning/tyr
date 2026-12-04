# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only
"""Evaluation of ground Datalog programs."""

# Import all classes for better IDE support

from pytyr._pytyr.datalog.ground import (
    ConstProgramWorkspace,
    MaxAchieverGoalOverrideProgramExecutionContext,
    MaxAchieverGoalOverrideProgramWorkspace,
    MaxAchieverGoalProgramExecutionContext,
    MaxAchieverGoalProgramWorkspace,
    MaxGoalOverrideProgramExecutionContext,
    MaxGoalOverrideProgramWorkspace,
    MaxGoalProgramExecutionContext,
    MaxGoalProgramWorkspace,
    MaxMinCostAnnotationWithAchieversPolicy,
    MaxOverrideProgramExecutionContext,
    MaxOverrideProgramWorkspace,
    MaxProgramExecutionContext,
    MaxProgramWorkspace,
    PredicateAnnotations,
    Program,
    RuleCostOverridePolicy,
    SumGoalOverrideProgramExecutionContext,
    SumGoalOverrideProgramWorkspace,
    SumGoalProgramExecutionContext,
    SumGoalProgramWorkspace,
    SumOverrideProgramExecutionContext,
    SumOverrideProgramWorkspace,
    SumProgramExecutionContext,
    SumProgramWorkspace,
    UnannotatedProgramExecutionContext,
    UnannotatedProgramWorkspace,
    WitnessAnnotation,
    compute_model,
)
