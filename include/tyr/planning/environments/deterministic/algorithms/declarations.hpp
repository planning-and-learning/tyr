// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_DECLARATIONS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_DECLARATIONS_HPP_

#include <cstdint>

namespace tyr::planning
{

/// How parallel search workers hold states: all in one shared storage, or each state with the worker its hash selects
/// (DistHashMode), which other workers send it to.
enum class StateOwnership : uint8_t
{
    SHARED,
    DISTRIBUTED,
};

enum class DistHashMode : uint8_t
{
    RANDOM,
    LMCUT,
};

enum class SearchStatus : uint8_t
{
    IN_PROGRESS,
    OUT_OF_TIME,
    OUT_OF_STATES,
    FAILED,
    EXHAUSTED,
    CYCLE,
    SOLVED,
    UNSOLVABLE
};

enum class TransitionOutcome : uint8_t
{
    OPENED,
    RELAXED,
    DUPLICATE,
    PRUNED,
    DEAD_END,
    GOAL,
};

}

#endif
