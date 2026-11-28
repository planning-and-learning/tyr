/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_budget.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace tyr::planning::gbfs_lazy
{

/// Default of Options::boost_preferred_queue: the boost given to the preferred queue when search makes progress.
inline constexpr ygg::uint_t default_boost_preferred_queue = 1000;

template<TaskKind Kind>
struct Options
{
    /// Optional initial node. It must belong to this task; search materializes it in the caller repository while preserving its metric.
    std::optional<OwnedNodeRecordView<Kind>> start_node = std::nullopt;
    EventHandlerPtr<Kind> event_handler = nullptr;
    PruningStrategyPtr<Kind> pruning_strategy = nullptr;
    GoalStrategyPtr<Kind> goal_strategy = nullptr;
    SearchBudget search_budget;
    CostMode cost_mode = CostMode::GENERAL;
    bool use_preferred_actions = true;
    ygg::uint_t boost_preferred_queue = default_boost_preferred_queue;
    /// Values above one enable parallel search. A concurrent state repository shares storage; a private one is hash-distributed.
    size_t num_search_workers = 1;
    DistHashMode dist_hash_mode = DistHashMode::RANDOM;
    bool collect_destination_lock_statistics = false;
    uint64_t random_seed = 0;
    bool shuffle_labeled_succ_nodes = false;

    Options() = default;
};

template<TaskKind Kind>
SearchResult<Kind> find_solution(Task<Kind>& task,
                                 StateRepository<Kind>& state_repository,
                                 AxiomEvaluator<Kind>& axiom_evaluator,
                                 SuccessorGenerator<Kind>& successor_generator,
                                 Heuristic<Kind>& heuristic,
                                 const Options<Kind>& options = Options<Kind>());

/// @brief Adapter that exposes GBFS lazy search through the generic solver interface.
template<TaskKind Kind>
struct Solver
{
    TaskPtr<Kind> task;
    StateRepositoryPtr<Kind> state_repository;
    AxiomEvaluatorPtr<Kind> axiom_evaluator;
    SuccessorGeneratorPtr<Kind> successor_generator;
    HeuristicPtr<Kind> heuristic;
    Options<Kind> options;

    OwnedNodeRecordView<Kind> normalize_start_node(std::optional<OwnedNodeRecordView<Kind>> start_node)
    {
        if (!task)
            throw std::invalid_argument("gbfs_lazy::Solver::normalize_start_node(): task is required.");
        if (!state_repository)
            throw std::invalid_argument("gbfs_lazy::Solver::normalize_start_node(): state repository is required.");
        if (!axiom_evaluator)
            throw std::invalid_argument("gbfs_lazy::Solver::normalize_start_node(): axiom evaluator is required.");
        if (!start_node)
            start_node = options.start_node;

        const auto node = tyr::planning::normalize_start_node(*task, *state_repository, *axiom_evaluator, start_node);
        return OwnedNodeRecordView<Kind>(urd::resolve(node, *state_repository).pack(), state_repository.get());
    }

    SearchResult<Kind> solve()
    {
        if (!task)
            throw std::invalid_argument("gbfs_lazy::Solver::solve(): task is required.");
        if (!state_repository)
            throw std::invalid_argument("gbfs_lazy::Solver::solve(): state repository is required.");
        if (!axiom_evaluator)
            throw std::invalid_argument("gbfs_lazy::Solver::solve(): axiom evaluator is required.");
        if (!successor_generator)
            throw std::invalid_argument("gbfs_lazy::Solver::solve(): successor generator is required.");
        if (!heuristic)
            throw std::invalid_argument("gbfs_lazy::Solver::solve(): heuristic is required.");

        return find_solution(*task, *state_repository, *axiom_evaluator, *successor_generator, *heuristic, options);
    }
};
}

#endif
