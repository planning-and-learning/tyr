// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/siw.hpp"

#include "tyr/planning/environments/deterministic/algorithms/brfs.hpp"
#include "tyr/planning/environments/deterministic/algorithms/serialized.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

namespace tyr::planning::siw
{

template<TaskKind Kind>
SearchResult<Kind> find_solution(iw::Solver<Kind>& iw_solver, const Options<Kind>& options)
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

template SearchResult<LiftedTag> find_solution(iw::Solver<LiftedTag>&, const Options<LiftedTag>&);
template SearchResult<GroundTag> find_solution(iw::Solver<GroundTag>&, const Options<GroundTag>&);
}  // namespace tyr::planning::siw
