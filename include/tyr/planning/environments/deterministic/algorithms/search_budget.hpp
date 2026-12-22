// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_BUDGET_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_BUDGET_HPP_

#include <chrono>
#include <optional>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

struct SearchBudget
{
    /// Per worker of a parallel search (the threads of all processes), each counting the start: the search stops when one
    /// exceeds it.
    std::optional<ygg::uint_t> max_num_states = std::nullopt;
    std::optional<std::chrono::steady_clock::duration> max_time = std::nullopt;
};

}  // namespace tyr::planning

#endif
