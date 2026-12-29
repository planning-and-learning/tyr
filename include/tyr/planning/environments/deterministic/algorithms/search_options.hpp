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
#include <urd/elements/concepts.hpp>

namespace tyr::planning
{

/// The options A*, GBFS and breadth-first search share; `EventHandlerPtr` is the search's own.
template<TaskKind Kind, typename EventHandlerPtr>
struct SearchOptions
{
    /// Optional initial node. It must belong to this task; search materializes it in the caller repository while
    /// preserving its metric (breadth-first search restarts unit depth at zero).
    std::optional<OwnedUnextendedNodeBuilderView<Kind>> start_node = std::nullopt;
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

    using fields = urd::Fields<urd::field<"start_node", &SearchOptions::start_node>,
                               urd::field<"event_handler", &SearchOptions::event_handler>,
                               urd::field<"pruning_strategy", &SearchOptions::pruning_strategy>,
                               urd::field<"goal_strategy", &SearchOptions::goal_strategy>,
                               urd::field<"search_budget", &SearchOptions::search_budget>,
                               urd::field<"num_shared_search_workers", &SearchOptions::num_shared_search_workers>,
                               urd::field<"num_distributed_search_workers", &SearchOptions::num_distributed_search_workers>,
                               urd::field<"state_ownership", &SearchOptions::state_ownership>,
                               urd::field<"dist_hash_mode", &SearchOptions::dist_hash_mode>,
                               urd::field<"random_seed", &SearchOptions::random_seed>,
                               urd::field<"shuffle_successors", &SearchOptions::shuffle_successors>>;
};

}

#endif
