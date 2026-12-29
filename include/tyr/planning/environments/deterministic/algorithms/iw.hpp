// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/brfs.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/event_handler.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/novelty_table.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/pruning_strategy.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/utils.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_budget.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/handles.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <urd/elements/concepts.hpp>
#include <utility>

namespace tyr::planning::iw
{

template<TaskKind Kind>
struct Options
{
    /// Optional initial node for every width subsearch; when set, it overrides the underlying BrFS option, must belong to the same task, and restarts unit
    /// depth at zero.
    std::optional<OwnedUnextendedNodeBuilderView<Kind>> start_node = std::nullopt;
    EventHandlerPtr<Kind> event_handler = nullptr;
    GoalStrategyPtr<Kind> goal_strategy = nullptr;
    /// State limits apply to each width subsearch; the time limit spans all widths.
    SearchBudget search_budget;
    uint64_t random_seed = 0;
    bool shuffle_successors = false;

    using fields = urd::Fields<urd::field<"start_node", &Options::start_node>,
                               urd::field<"event_handler", &Options::event_handler>,
                               urd::field<"goal_strategy", &Options::goal_strategy>,
                               urd::field<"search_budget", &Options::search_budget>,
                               urd::field<"random_seed", &Options::random_seed>,
                               urd::field<"shuffle_successors", &Options::shuffle_successors>>;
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
        m_max_arity(max_arity_),
        m_options(std::move(options_)),
        m_brfs_solver(std::move(brfs_solver))
    {
    }

    /// The largest novelty arity it searches with.
    [[nodiscard]] ygg::uint_t& max_arity() noexcept { return m_max_arity; }

    [[nodiscard]] ygg::uint_t max_arity() const noexcept { return m_max_arity; }

    /// Its options, which each solve() runs with.
    [[nodiscard]] Options<Kind>& options() noexcept { return m_options; }

    [[nodiscard]] const Options<Kind>& options() const noexcept { return m_options; }

    [[nodiscard]] const brfs::Solver<Kind>& brfs_solver() const noexcept { return m_brfs_solver; }

    /// Whether its searches run over several processes.
    [[nodiscard]] bool is_distributed() const noexcept { return m_brfs_solver.is_distributed(); }

    OwnedUnextendedNodeBuilderView<Kind> normalize_start_node(std::optional<OwnedUnextendedNodeBuilderView<Kind>> start_node)
    {
        if (!start_node)
            start_node = m_options.start_node;
        return m_brfs_solver.normalize_start_node(start_node);
    }

    /// The environment it searches in: its breadth-first search's.
    [[nodiscard]] const std::shared_ptr<Environment<DeterministicTag, Kind>>& environment() const noexcept { return m_brfs_solver.environment(); }

    /// The state repository its nodes are of: its breadth-first search's.
    [[nodiscard]] StateRepository<Kind>& state_repository() const { return m_brfs_solver.state_repository(); }

    SearchResult<Kind> solve() { return find_solution(m_brfs_solver, m_max_arity, m_options); }

private:
    ygg::uint_t m_max_arity;
    Options<Kind> m_options;
    brfs::Solver<Kind> m_brfs_solver;
};
}

#endif
