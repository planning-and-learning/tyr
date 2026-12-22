// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_OPTIONS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_OPTIONS_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_budget.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace tyr::planning
{

/// The options A*, GBFS and breadth-first search share; `EventHandlerPtr` is the search's own.
template<TaskKind Kind, typename EventHandlerPtr>
struct SearchOptions
{
    /// Optional initial node. It must belong to this task; search materializes it in the caller repository while
    /// preserving its metric (breadth-first search restarts unit depth at zero).
    std::optional<OwnedNodeBuilderView<Kind>> start_node = std::nullopt;
    EventHandlerPtr event_handler = nullptr;
    PruningStrategyPtr<Kind> pruning_strategy = nullptr;
    GoalStrategyPtr<Kind> goal_strategy = nullptr;
    SearchBudget search_budget;
    /// The threads of each process; above one enables parallel search.
    size_t num_shared_search_workers = 1;
    /// The processes (MPI ranks, started by mpiexec, each running this search with the same options); above one enables
    /// distributed search, with num_shared_search_workers threads in each process.
    size_t num_distributed_search_workers = 1;
    StateOwnership state_ownership = StateOwnership::DISTRIBUTED;
    DistHashMode dist_hash_mode = DistHashMode::RANDOM;
    uint64_t random_seed = 0;
    bool shuffle_successors = false;
};

}

#endif
