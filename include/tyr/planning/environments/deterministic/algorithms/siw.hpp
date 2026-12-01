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
#include <utility>

namespace tyr::planning::siw
{

template<TaskKind Kind>
struct Options
{
    /// Optional initial node for the first serialized IW subsearch; when a subsearch runs, it must belong to the underlying solver's task.
    std::optional<OwnedNodeRecordView<Kind>> start_node = std::nullopt;
    EventHandlerPtr<Kind> event_handler = nullptr;
    GoalStrategyPtr<Kind> subgoal_strategy = nullptr;
    GoalStrategyPtr<Kind> goal_strategy = nullptr;
    ygg::uint_t max_num_subsearches = std::numeric_limits<ygg::uint_t>::max();

    Options() = default;
};

template<TaskKind Kind>
SearchResult<Kind> find_solution(iw::Solver<Kind>& iw_solver, const Options<Kind>& options = Options<Kind>())
{
    if (!iw_solver.brfs_solver.environment)
        throw std::invalid_argument("siw::find_solution(...): IW BRFS environment is required.");
    const auto task = iw_solver.brfs_solver.environment->state_repository()->task();

    auto serialized_options = serialized::Options<Kind, iw::Statistics<Kind>> {};
    serialized_options.start_node = options.start_node;
    serialized_options.event_handler = options.event_handler ? options.event_handler : DefaultEventHandler<Kind>::create();
    serialized_options.subgoal_strategy = options.subgoal_strategy ? options.subgoal_strategy : SerializedGoalStrategy<Kind>::create(task);
    serialized_options.goal_strategy = options.goal_strategy ? options.goal_strategy : ConjunctiveGoalStrategy<Kind>::create(task, iw_solver.brfs_solver.environment->monitors());
    serialized_options.max_num_subsearches = options.max_num_subsearches;
    serialized_options.max_time =
        iw_solver.options.search_budget.max_time ? iw_solver.options.search_budget.max_time : iw_solver.brfs_solver.options.search_budget.max_time;

    if (!iw_solver.options.event_handler)
        iw_solver.options.event_handler = iw::DefaultEventHandler<Kind>::create();

    return serialized::find_solution(iw_solver,
                                     serialized_options,
                                     [](const iw::Solver<Kind>& local_solver, const SearchResult<Kind>&) -> const iw::Statistics<Kind>*
                                     { return local_solver.options.event_handler ? &local_solver.options.event_handler->statistics() : nullptr; });
}

template<TaskKind Kind>
struct Solver
{
    iw::Solver<Kind> iw_solver;
    Options<Kind> options;

    OwnedNodeRecordView<Kind> normalize_start_node(std::optional<OwnedNodeRecordView<Kind>> start_node)
    {
        if (!start_node)
            start_node = options.start_node;
        return iw_solver.normalize_start_node(start_node);
    }

    SearchResult<Kind> solve() { return find_solution(iw_solver, options); }
};

}  // namespace tyr::planning::siw

#endif
