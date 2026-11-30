// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_SPACE_SEARCH_NODE_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_SPACE_SEARCH_NODE_HPP_

#include "tyr/planning/accumulators.hpp"

#include <concepts>
#include <cstdint>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

enum class SearchNodeStatus : uint8_t
{
    GOAL = 0,
    DEAD_END = 1,
    CLOSED = 2,
    OPEN = 3,
    NEW = 4,
    HEURISTIC_PENDING = 5,
};

template<typename T, typename ParentState>
concept SearchNodeConcept = requires(const T a) {
    { a.parent_state } -> std::convertible_to<ParentState>;
    { a.g_value } -> std::convertible_to<ygg::float_t>;
    { a.accumulators } -> std::convertible_to<Accumulators>;
};

}

#endif
