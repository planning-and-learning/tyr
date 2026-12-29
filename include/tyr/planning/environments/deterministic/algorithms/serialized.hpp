// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SERIALIZED_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SERIALIZED_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/concepts.hpp"
#include "tyr/planning/environments/deterministic/algorithms/serialized/event_handler.hpp"
#include "tyr/planning/environments/deterministic/algorithms/serialized/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/serialized_concepts.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/environments/successors/successor_concepts.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/strategies/goal.hpp"

#include <algorithm>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <stdexcept>
#include <urd/elements/child.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/clone.hpp>
#include <urd/elements/copy.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vector>

namespace tyr::planning::serialized
{

template<TaskKind Kind, std::copy_constructible Stats = tyr::planning::Statistics>
struct Options
{
    /// Optional initial node for the first subsearch; when a subsearch runs, it must belong to the subsolver's task.
    std::optional<OwnedUnextendedNodeBuilderView<Kind>> start_node = std::nullopt;
    EventHandlerPtr<Kind, Stats> event_handler = nullptr;
    GoalStrategyPtr<Kind> subgoal_strategy = nullptr;
    GoalStrategyPtr<Kind> goal_strategy = nullptr;
    ygg::uint_t max_num_subsearches = std::numeric_limits<ygg::uint_t>::max();
    /// Total wall-clock budget shared by all subsearches.
    std::optional<std::chrono::steady_clock::duration> max_time = std::nullopt;

    Options() = default;
};

namespace detail
{

/// The plan from `start` (a node of `repository`'s, its state by its key) through `steps` (successors of `repository`,
/// built), its start node built (built_node) and its steps moved into it, each a builder of the repository's pool.
template<TaskKind Kind>
OwnedPlanBuilderView<DeterministicTag, Kind>
make_plan(const StateRepository<Kind>& repository, const OwnedUnextendedNodeBuilderView<Kind>& start, SuccessorList<DeterministicTag, Kind> steps)
{
    auto plan = PlanBuilder<DeterministicTag, Kind>();
    urd::builder_of(plan.start_node, repository.builders()) = built_node<Kind>(start);
    plan.successors.reserve(steps.size());
    for (auto& step : steps)
        urd::builder_of(plan.successors.emplace_back(), repository.builders()) = std::move(step);
    return urd::resolve(std::move(plan), repository);
}

template<TaskKind Kind>
SearchResult<Kind> make_empty_result(const OwnedUnextendedNodeBuilderView<Kind>& start_node, SearchStatus status)
{
    auto result = SearchResult<Kind> {};
    result.status = status;
    result.plan.emplace(make_plan(start_node.context(), start_node, SuccessorList<DeterministicTag, Kind> {}));
    return result;
}

/// A view of a plan's builder, however it holds it (borrowed, owned or shared).
template<typename V, typename E, typename Kind>
concept PlanBuilderViewConcept = urd::RecordView<V> && std::same_as<urd::record_of<V>, PlanBuilder<E, Kind>>;

/// Appends the steps of `subplan` (its nodes built, as a search makes them) to `successors`, each its label and its node
/// built, the node one of the solver's repository; the last is kept in `current_node`. Its metric continues
/// `current_node`'s, whether the subsearch started from that one (A*, GBFS) or from 0 (BrFS).
template<TaskKind Kind, SolverConcept<Kind> Solver, PlanBuilderViewConcept<DeterministicTag, Kind> Subplan>
void append_plan(Solver& solver, const Subplan& subplan, OwnedUnextendedNodeBuilderView<Kind>& current_node, SuccessorList<DeterministicTag, Kind>& successors)
{
    auto& repository = solver.state_repository();
    const auto offset = current_node.metric() - subplan.start_node().metric();
    for (const auto& labeled_succ_node : subplan)
    {
        auto node = keyed_node<Kind>(labeled_succ_node.node());
        node.metric = ygg::FloatTolerance<ygg::float_t>::canonicalize(node.metric + offset);
        current_node = solver.normalize_start_node(urd::resolve(std::move(node), labeled_succ_node.node().context()));
        auto& labeled = successors.emplace_back();
        // Its label, built in the subplan's repository, cloned into the solver's pools (they outlive the subplan's).
        const auto label = std::get<TransitionLabel<Kind>>(labeled_succ_node.label().form());
        urd::builder_of(labeled.label, repository.builders()) = urd::clone(urd::record(label), repository.builders());
        urd::builder_of(labeled.node, repository.builders()) = built_node<Kind>(current_node);
    }
}

template<TaskKind Kind>
struct ReachedSubgoal
{
    OwnedUnextendedNodeBuilderView<Kind> node;
    size_t plan_position;
};

template<TaskKind Kind>
std::optional<size_t> find_reached_subgoal(const urd::Sequence<ReachedSubgoal<Kind>>& reached_subgoals, const OwnedUnextendedNodeBuilderView<Kind>& node)
{
    for (const auto& reached_subgoal : reached_subgoals)
    {
        if (reached_subgoal.node.state() == node.state())
            return reached_subgoal.plan_position;
    }

    return std::nullopt;
}

/// Whether the dynamic goal of `strategy` holds in the state of `node`, seeded by `seed`.
template<TaskKind Kind>
bool is_dynamic_goal_satisfied(GoalStrategy<Kind>& strategy,
                               const std::type_identity_t<ExtendedStateBuilderView<Kind>>& seed,
                               const OwnedUnextendedNodeBuilderView<Kind>& node,
                               AxiomEvaluator<Kind>& axiom_evaluator)
{
    const auto state = axiom_evaluator.extend(node.state().unpack());
    return strategy.is_dynamic_goal_satisfied(seed, state);
}

}

template<TaskKind Kind, SerializedSolverConcept<Kind> Solver, std::copy_constructible Stats, typename Reader>
    requires requires(Reader& reader, const Solver& solver, const SearchResult<Kind>& result) {
        { std::invoke(reader, solver, result) } -> std::same_as<const Stats*>;
    }
SearchResult<Kind> find_solution(Solver& solver, const Options<Kind, Stats>& options, Reader read_statistics)
{
    const auto event_handler = options.event_handler ? options.event_handler : DefaultEventHandler<Kind, Stats>::create();

    if (!options.subgoal_strategy)
        throw std::invalid_argument("serialized::find_solution(...): subgoal strategy is required.");
    if (!options.goal_strategy)
        throw std::invalid_argument("serialized::find_solution(...): goal strategy is required.");

    auto statistics = tyr::planning::Statistics {};
    auto worker_statistics = urd::Sequence<tyr::planning::Statistics> {};
    const auto search_start = std::chrono::steady_clock::now();
    const auto max_time =
        options.max_time ? options.max_time : std::optional<std::chrono::steady_clock::duration>(std::as_const(solver).options().search_budget.max_time);
    const auto deadline = max_time ? std::make_optional(search_start + *max_time) : std::optional<std::chrono::steady_clock::time_point> {};
    statistics.set_search_start_time_point(search_start);

    // Where the next subsearch starts: the node the plan has reached, its metric and accumulators the plan's so far.
    auto current_node = solver.normalize_start_node(options.start_node);
    const auto combined_start_node = current_node;
    const auto& state_repository = combined_start_node.context();
    auto& axiom_evaluator = *solver.environment()->axiom_evaluator();
    const auto final_goal_seed = axiom_evaluator.extend(combined_start_node.state().unpack());

    event_handler->on_start_search();

    const auto finalize = [&](SearchResult<Kind> result)
    {
        const auto search_end = std::chrono::steady_clock::now();
        statistics.set_search_end_time_point(search_end);
        for (auto& worker : worker_statistics)
        {
            worker.set_search_start_time_point(search_start);
            worker.set_search_end_time_point(search_end);
        }
        result.statistics = statistics;
        result.worker_statistics = worker_statistics;
        if (result.plan && result.status == SearchStatus::SOLVED)
            event_handler->on_solved(*result.plan);
        event_handler->on_end_search(result.status, result.statistics);
        return result;
    };

    if (!options.goal_strategy->is_static_goal_satisfied(*final_goal_seed.context().task()))
    {
        auto result = SearchResult<Kind> {};
        result.status = SearchStatus::UNSOLVABLE;
        return finalize(std::move(result));
    }

    if (options.goal_strategy->is_dynamic_goal_satisfied(final_goal_seed, final_goal_seed))
        return finalize(detail::make_empty_result(combined_start_node, SearchStatus::SOLVED));

    if (options.max_num_subsearches == 0)
        return finalize(detail::make_empty_result(combined_start_node, SearchStatus::EXHAUSTED));

    auto combined_successors = SuccessorList<DeterministicTag, Kind> {};
    auto reached_subgoals = urd::Sequence<detail::ReachedSubgoal<Kind>> { { combined_start_node, 0 } };

    for (auto subsearch_index = ygg::uint_t { 0 }; subsearch_index < options.max_num_subsearches; ++subsearch_index)
    {
        const auto subsearch_start = std::chrono::steady_clock::now();
        if (deadline && subsearch_start >= *deadline && !std::as_const(solver).is_distributed())
        {
            auto result = SearchResult<Kind> {};
            result.status = SearchStatus::OUT_OF_TIME;
            if (!combined_successors.empty())
                result.plan = detail::make_plan(state_repository, combined_start_node, std::move(combined_successors));
            return finalize(std::move(result));
        }

        auto local_solver = solver;
        local_solver.options().start_node = current_node;
        local_solver.options().goal_strategy = options.subgoal_strategy;

        event_handler->on_start_subsearch(subsearch_index);

        if (deadline)
            local_solver.options().search_budget.max_time = std::max(*deadline - std::chrono::steady_clock::now(), std::chrono::steady_clock::duration::zero());
        auto sub_result = local_solver.solve();
        statistics.add(sub_result.statistics);
        worker_statistics.resize(std::max(worker_statistics.size(), sub_result.worker_statistics.size()));
        for (size_t i = 0; i < sub_result.worker_statistics.size(); ++i)
            worker_statistics[i].add(sub_result.worker_statistics[i]);

        if (const auto* reported_statistics = std::invoke(read_statistics, std::as_const(local_solver), std::as_const(sub_result)))
            event_handler->add_subsearch_statistics(sub_result.statistics, *reported_statistics);

        event_handler->on_end_subsearch(subsearch_index, sub_result.status);

        if (sub_result.status != SearchStatus::SOLVED)
            return finalize(std::move(sub_result));

        if (!sub_result.plan)
        {
            auto result = SearchResult<Kind> {};
            result.status = SearchStatus::FAILED;
            return finalize(std::move(result));
        }

        if (sub_result.plan->empty())
        {
            auto result = SearchResult<Kind> {};
            result.status = detail::is_dynamic_goal_satisfied(*options.goal_strategy, final_goal_seed, current_node, axiom_evaluator) ? SearchStatus::SOLVED :
                                                                                                                                        SearchStatus::EXHAUSTED;
            result.plan = detail::make_plan(state_repository, combined_start_node, std::move(combined_successors));

            return finalize(std::move(result));
        }

        detail::append_plan(solver, *sub_result.plan, current_node, combined_successors);

        if (detail::is_dynamic_goal_satisfied(*options.goal_strategy, final_goal_seed, current_node, axiom_evaluator))
        {
            auto result = SearchResult<Kind> {};
            result.status = SearchStatus::SOLVED;
            result.plan = detail::make_plan(state_repository, combined_start_node, std::move(combined_successors));

            return finalize(std::move(result));
        }

        if (const auto cycle_begin = detail::find_reached_subgoal(reached_subgoals, current_node))
        {
            auto result = SearchResult<Kind> {};
            result.status = SearchStatus::CYCLE;
            result.plan = detail::make_plan(state_repository, combined_start_node, std::move(combined_successors));
            result.cycle_range = std::pair<size_t, size_t> { *cycle_begin, result.plan->size() };

            return finalize(std::move(result));
        }

        reached_subgoals.push_back(detail::ReachedSubgoal<Kind> { current_node, combined_successors.size() });
    }

    auto result = SearchResult<Kind> {};
    result.status = SearchStatus::EXHAUSTED;
    result.plan = detail::make_plan(state_repository, combined_start_node, std::move(combined_successors));
    return finalize(std::move(result));
}

template<TaskKind Kind, SerializedSolverConcept<Kind> Solver>
SearchResult<Kind> find_solution(Solver& solver, const Options<Kind>& options = {})
{
    return find_solution<Kind>(solver, options, [](const Solver&, const SearchResult<Kind>& result) { return &result.statistics; });
}

template<TaskKind Kind, SerializedSolverConcept<Kind> Subsolver>
struct Solver
{
    Subsolver subsolver;
    Options<Kind> options;

    OwnedUnextendedNodeBuilderView<Kind> normalize_start_node(std::optional<OwnedUnextendedNodeBuilderView<Kind>> start_node)
    {
        if (!start_node)
            start_node = options.start_node;
        return subsolver.normalize_start_node(start_node);
    }

    SearchResult<Kind> solve() { return find_solution<Kind>(subsolver, options); }
};

}  // namespace tyr::planning::serialized

#endif
