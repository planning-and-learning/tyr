// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_HPP_

#include "tyr/planning/handles.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/brfs.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/event_handler.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/novelty_table.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/pruning_strategy.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/utils.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_budget.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>

namespace tyr::planning::iw
{

template<TaskKind Kind>
struct Options
{
    /// Optional initial node for every width subsearch; when set, it overrides the underlying BrFS option, must belong to the same task, and restarts unit
    /// depth at zero.
    std::optional<OwnedNodeRecordView<Kind>> start_node = std::nullopt;
    EventHandlerPtr<Kind> event_handler = nullptr;
    GoalStrategyPtr<Kind> goal_strategy = nullptr;
    /// State limits apply to each width subsearch; the time limit spans all widths.
    SearchBudget search_budget;
    uint64_t random_seed = 0;
    bool shuffle_labeled_succ_nodes = false;

    Options() = default;
};

template<TaskKind Kind>
SearchResult<Kind> find_solution(brfs::Solver<Kind>& brfs_solver, ygg::uint_t max_arity, const Options<Kind>& options = Options<Kind>());

/// @brief Adapter that exposes IW search through the generic solver interface: its breadth-first search fixed when it is
/// made, its arity and options its own.
template<TaskKind Kind>
class Solver
{
public:
    /// Novelty reads a state's atoms, not its temporal part (open actions, their network): it would prune states that differ
    /// only there, so IW takes no temporal task.
    static constexpr std::string_view algorithm_name = "iw";
    static constexpr bool handles_temporal = false;

    explicit Solver(brfs::Solver<Kind> brfs_solver, ygg::uint_t max_arity_ = MaxArity, Options<Kind> options_ = {}) :
        max_arity(max_arity_),
        options(std::move(options_)),
        m_brfs_solver(std::move(brfs_solver))
    {
    }

    ygg::uint_t max_arity;
    Options<Kind> options;

    [[nodiscard]] const brfs::Solver<Kind>& brfs_solver() const noexcept { return m_brfs_solver; }

    OwnedNodeRecordView<Kind> normalize_start_node(std::optional<OwnedNodeRecordView<Kind>> start_node)
    {
        if (!start_node)
            start_node = options.start_node;
        return m_brfs_solver.normalize_start_node(start_node);
    }

    /// The state repository its nodes are of: its breadth-first search's.
    StateRepository<Kind>& state_repository() const { return m_brfs_solver.state_repository(); }

    SearchResult<Kind> solve() { return find_solution(m_brfs_solver, max_arity, options); }

private:
    brfs::Solver<Kind> m_brfs_solver;
};
}

#endif
