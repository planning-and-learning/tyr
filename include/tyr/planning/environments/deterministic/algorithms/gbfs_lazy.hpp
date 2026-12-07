// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_budget.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace tyr::planning::gbfs_lazy
{

/// Default of Options::boost_preferred_queue: the boost given to the preferred queue when search makes progress.
inline constexpr ygg::uint_t default_boost_preferred_queue = 1000;

/// A parallel lazy GBFS (num_search_workers > 1). ponytail: its plan reconstruction does not reproduce a temporal
/// transition (the regenerated state's temporal network differs from the one routed), so it takes no temporal task until
/// that is designed.
struct Parallel
{
    static constexpr std::string_view algorithm_name = "gbfs_lazy::find_solution(...) with num_search_workers > 1";
    static constexpr bool handles_temporal = false;
};

template<TaskKind Kind>
struct Options
{
    /// Optional initial node. It must belong to this task; search materializes it in the caller repository while preserving its metric.
    std::optional<OwnedNodeBuilderView<Kind>> start_node = std::nullopt;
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
    bool shuffle_successors = false;

    Options() = default;
};

/// The search in `environment` (a deterministic one: an environment that exists fits its task, temporal ones included).
template<TaskKind Kind>
SearchResult<Kind> find_solution(Environment<DeterministicTag, Kind>& environment, Heuristic<Kind>& heuristic, const Options<Kind>& options = Options<Kind>());

/// @brief Adapter that exposes the search through the generic solver interface: its environment and heuristic fixed when it is
/// made, its options its own.
template<TaskKind Kind>
class Solver
{
public:
    /// Over `environment` and `heuristic` (invalid_argument where either is none), with `options`.
    Solver(std::shared_ptr<Environment<DeterministicTag, Kind>> environment, HeuristicPtr<Kind> heuristic, Options<Kind> options_ = {}) :
        m_options(std::move(options_)),
        m_environment(std::move(environment)),
        m_heuristic(std::move(heuristic))
    {
        if (!m_environment)
            throw std::invalid_argument("gbfs_lazy::Solver: environment is required.");
        if (!m_heuristic)
            throw std::invalid_argument("gbfs_lazy::Solver: heuristic is required.");
    }

    /// Its options, which each solve() runs with.
    [[nodiscard]] Options<Kind>& options() noexcept { return m_options; }

    [[nodiscard]] const Options<Kind>& options() const noexcept { return m_options; }

    [[nodiscard]] const std::shared_ptr<Environment<DeterministicTag, Kind>>& environment() const noexcept { return m_environment; }

    [[nodiscard]] const HeuristicPtr<Kind>& heuristic() const noexcept { return m_heuristic; }

    /// The state repository its nodes are of: its environment's.
    [[nodiscard]] StateRepository<Kind>& state_repository() const { return *m_environment->state_repository(); }

    OwnedNodeBuilderView<Kind> normalize_start_node(std::optional<OwnedNodeBuilderView<Kind>> start_node)
    {
        if (!start_node)
            start_node = m_options.start_node;

        auto& state_repository = *m_environment->state_repository();
        const auto node = tyr::planning::normalize_start_node(*state_repository.task(), state_repository, *m_environment->axiom_evaluator(), start_node);
        return OwnedNodeBuilderView<Kind>(keyed_node<Kind>(urd::resolve(node, state_repository)), &state_repository);
    }

    SearchResult<Kind> solve() { return find_solution(*m_environment, *m_heuristic, m_options); }

private:
    Options<Kind> m_options;
    std::shared_ptr<Environment<DeterministicTag, Kind>> m_environment;
    HeuristicPtr<Kind> m_heuristic;
};
}

#endif
