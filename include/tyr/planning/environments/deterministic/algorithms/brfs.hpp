// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_BRFS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_BRFS_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_budget.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace tyr::planning::brfs
{

template<TaskKind Kind>
struct Options
{
    static constexpr CostMode cost_mode = CostMode::UNIT;

    /// Optional initial node. It must belong to this task; search materializes its state in the caller repository and restarts unit depth at zero.
    std::optional<OwnedNodeRecordView<Kind>> start_node = std::nullopt;
    EventHandlerPtr<Kind> event_handler = nullptr;
    PruningStrategyPtr<Kind> pruning_strategy = nullptr;
    GoalStrategyPtr<Kind> goal_strategy = nullptr;
    SearchBudget search_budget;
    /// Values above one enable parallel search. A concurrent state repository shares storage; a private one is hash-distributed.
    size_t num_search_workers = 1;
    DistHashMode dist_hash_mode = DistHashMode::RANDOM;
    bool collect_destination_lock_statistics = false;
    uint64_t random_seed = 0;
    bool shuffle_labeled_succ_nodes = false;

    Options() = default;
};

/// The search in `environment` (a deterministic one: an environment that exists fits its task, temporal ones included).
template<TaskKind Kind>
SearchResult<Kind> find_solution(Environment<DeterministicTag, Kind>& environment, const Options<Kind>& options = Options<Kind>());

/// @brief Adapter that exposes the search through the generic solver interface.
template<TaskKind Kind>
struct Solver
{
    std::shared_ptr<Environment<DeterministicTag, Kind>> environment;
    Options<Kind> options {};

    OwnedNodeRecordView<Kind> normalize_start_node(std::optional<OwnedNodeRecordView<Kind>> start_node)
    {
        if (!environment)
            throw std::invalid_argument("brfs::Solver::normalize_start_node(): environment is required.");
        if (!start_node)
            start_node = options.start_node;

        auto& state_repository = *environment->state_repository();
        const auto node = tyr::planning::normalize_start_node(*state_repository.task(), state_repository, *environment->axiom_evaluator(), start_node);
        return OwnedNodeRecordView<Kind>(urd::resolve(node, state_repository).pack(), &state_repository);
    }

    SearchResult<Kind> solve()
    {
        if (!environment)
            throw std::invalid_argument("brfs::Solver::solve(): environment is required.");

        return find_solution(*environment, options);
    }
};
}

#endif
