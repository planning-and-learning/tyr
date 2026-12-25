// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SIW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SIW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw.hpp"
#include "tyr/planning/environments/deterministic/algorithms/serialized.hpp"
#include "tyr/planning/environments/deterministic/algorithms/siw/event_handler.hpp"
#include "tyr/planning/environments/deterministic/algorithms/siw/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/strategies/goal.hpp"

#include <limits>
#include <optional>
#include <stdexcept>
#include <urd/elements/concepts.hpp>
#include <utility>

namespace tyr::planning::siw
{

template<TaskKind Kind>
struct Options
{
    /// Optional initial node for the first serialized IW subsearch; when a subsearch runs, it must belong to the underlying solver's task.
    std::optional<OwnedNodeBuilderView<Kind>> start_node = std::nullopt;
    EventHandlerPtr<Kind> event_handler = nullptr;
    GoalStrategyPtr<Kind> subgoal_strategy = nullptr;
    GoalStrategyPtr<Kind> goal_strategy = nullptr;
    ygg::uint_t max_num_subsearches = std::numeric_limits<ygg::uint_t>::max();

    using fields = urd::Fields<urd::field<"start_node", &Options::start_node>,
                               urd::field<"event_handler", &Options::event_handler>,
                               urd::field<"subgoal_strategy", &Options::subgoal_strategy>,
                               urd::field<"goal_strategy", &Options::goal_strategy>,
                               urd::field<"max_num_subsearches", &Options::max_num_subsearches>>;
};

template<TaskKind Kind>
SearchResult<Kind> find_solution(iw::Solver<Kind>& iw_solver, const Options<Kind>& options = Options<Kind>())
{
    const auto task = iw_solver.state_repository().task();

    auto serialized_options = serialized::Options<Kind, iw::Statistics<Kind>> {};
    serialized_options.start_node = options.start_node;
    serialized_options.event_handler = options.event_handler ? options.event_handler : DefaultEventHandler<Kind>::create();
    serialized_options.subgoal_strategy = options.subgoal_strategy ? options.subgoal_strategy : SerializedGoalStrategy<Kind>::create(task);
    serialized_options.goal_strategy =
        options.goal_strategy ? options.goal_strategy : ConjunctiveGoalStrategy<Kind>::create(iw_solver.brfs_solver().environment()->axiom_evaluator());
    serialized_options.max_num_subsearches = options.max_num_subsearches;
    serialized_options.max_time =
        iw_solver.options().search_budget.max_time ? iw_solver.options().search_budget.max_time : iw_solver.brfs_solver().options().search_budget.max_time;

    if (!iw_solver.options().event_handler)
        iw_solver.options().event_handler = iw::DefaultEventHandler<Kind>::create();

    return serialized::find_solution(iw_solver,
                                     serialized_options,
                                     [](const iw::Solver<Kind>& local_solver, const SearchResult<Kind>&) -> const iw::Statistics<Kind>*
                                     { return local_solver.options().event_handler ? &local_solver.options().event_handler->statistics() : nullptr; });
}

/// @brief Adapter that exposes SIW search through the generic solver interface: its IW search fixed when it is made, its
/// options its own.
template<TaskKind Kind>
class Solver
{
public:
    explicit Solver(iw::Solver<Kind> iw_solver, Options<Kind> options_ = {}) : m_options(std::move(options_)), m_iw_solver(std::move(iw_solver)) {}

    /// Its options, which each solve() runs with.
    [[nodiscard]] Options<Kind>& options() noexcept { return m_options; }

    [[nodiscard]] const Options<Kind>& options() const noexcept { return m_options; }

    [[nodiscard]] const iw::Solver<Kind>& iw_solver() const noexcept { return m_iw_solver; }

    /// Whether its searches run over several processes.
    [[nodiscard]] bool is_distributed() const noexcept { return m_iw_solver.is_distributed(); }

    OwnedNodeBuilderView<Kind> normalize_start_node(std::optional<OwnedNodeBuilderView<Kind>> start_node)
    {
        if (!start_node)
            start_node = m_options.start_node;
        return m_iw_solver.normalize_start_node(start_node);
    }

    /// The state repository its nodes are of: its IW search's.
    [[nodiscard]] StateRepository<Kind>& state_repository() const { return m_iw_solver.state_repository(); }

    SearchResult<Kind> solve() { return find_solution(m_iw_solver, m_options); }

private:
    Options<Kind> m_options;
    iw::Solver<Kind> m_iw_solver;
};

}  // namespace tyr::planning::siw

#endif
