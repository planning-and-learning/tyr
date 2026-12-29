// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_CONCEPTS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_CONCEPTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_concepts.hpp"

#include <chrono>
#include <concepts>
#include <optional>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
template<TaskKind Kind>
struct SearchResult;

template<typename T, typename Kind>
concept SolverConcept = TaskKind<Kind> && requires(T& solver, std::optional<OwnedUnextendedNodeBuilderView<Kind>> start_node) {
    { solver.solve() } -> std::same_as<SearchResult<Kind>>;
    { solver.normalize_start_node(start_node) } -> std::same_as<OwnedUnextendedNodeBuilderView<Kind>>;
    { solver.state_repository() } -> std::same_as<StateRepository<Kind>&>;
    // Whether its searches run over several processes. A solver of searches then leaves a time limit to the next search,
    // which the processes end together, since their clocks differ.
    { std::as_const(solver).is_distributed() } -> std::same_as<bool>;
};

template<typename Options, typename Kind>
concept SolverOptionsConcept = TaskKind<Kind>
                               && requires(Options& options,
                                           std::optional<OwnedUnextendedNodeBuilderView<Kind>> start_node,
                                           GoalStrategyPtr<Kind> goal_strategy,
                                           std::optional<ygg::uint_t> max_num_states,
                                           std::optional<std::chrono::steady_clock::duration> max_time) {
                                      options.start_node = start_node;
                                      options.goal_strategy = goal_strategy;
                                      { std::as_const(options).search_budget.max_num_states } -> std::convertible_to<std::optional<ygg::uint_t>>;
                                      options.search_budget.max_num_states = max_num_states;
                                      {
                                          std::as_const(options).search_budget.max_time
                                      } -> std::convertible_to<std::optional<std::chrono::steady_clock::duration>>;
                                      options.search_budget.max_time = max_time;
                                  };
}

#endif