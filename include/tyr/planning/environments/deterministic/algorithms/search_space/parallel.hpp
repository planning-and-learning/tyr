// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_SPACE_PARALLEL_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_SPACE_PARALLEL_HPP_

#include "tyr/planning/environments/deterministic/algorithms/search_space/search_node.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_builder.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/worker_state_index.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <optional>
#include <span>
#include <stdexcept>
#include <tuple>
#include <urd/elements/clone.hpp>
#include <urd/elements/content.hpp>
#include <urd/elements/copy.hpp>
#include <urd/elements/equal_to.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning
{

/// Borrows the search space of one worker; the referenced objects must outlive the view.
template<TaskKind Kind, SearchNodeConcept<WorkerStateIndex<Kind>> SearchNode>
class WorkerSearchSpaceView
{
public:
    WorkerSearchSpaceView(Environment<DeterministicTag, Kind>& environment,
                          const urd::Sequence<SearchNode, urd::stable_refs>& search_nodes,
                          size_t state_index_divisor = 1) :
        m_environment(&environment),
        m_search_nodes(&search_nodes),
        m_state_index_divisor(state_index_divisor)
    {
    }

    /// The worker's environment: what generates its nodes' successors, over its services.
    [[nodiscard]] Environment<DeterministicTag, Kind>& environment() const noexcept { return *m_environment; }

    [[nodiscard]] StateRepository<Kind>& state_repository() const noexcept { return *m_environment->state_repository(); }

    [[nodiscard]] const urd::Sequence<SearchNode, urd::stable_refs>& search_nodes() const noexcept { return *m_search_nodes; }

    [[nodiscard]] const SearchNode& search_node(urd::index<UnextendedState<Kind>> state) const
    {
        assert(m_state_index_divisor > 0);
        const auto index = static_cast<size_t>(state.value) / m_state_index_divisor;
        assert(index < m_search_nodes->size());
        return (*m_search_nodes)[index];
    }

private:
    Environment<DeterministicTag, Kind>* m_environment;
    const urd::Sequence<SearchNode, urd::stable_refs>* m_search_nodes;
    size_t m_state_index_divisor;
};

/// A state of a plan's trajectory, registered in a state repository, with its path's cost and accumulators.
template<TaskKind Kind>
struct TrajectoryNode
{
    urd::index<UnextendedState<Kind>> state;
    ygg::float_t g_value { 0 };
    Accumulators accumulators;
};

template<>
struct PlanReconstructionPolicy<ParallelSearch>
{
    /// The plan along `trajectory`, whose states `environment`'s repository registers: each transition found again among
    /// the previous state's successors, the plan's nodes registered in `caller_state_repository`.
    template<TaskKind Kind>
    static PlanBuilder<DeterministicTag, Kind> extract_total_ordered_plan(Environment<DeterministicTag, Kind>& environment,
                                                                          std::span<const TrajectoryNode<Kind>> trajectory,
                                                                          StateRepository<Kind>& caller_state_repository,
                                                                          CostMode action_cost_mode = CostMode::GENERAL)
    {
        const auto& repository = *environment.state_repository();
        auto& builders = caller_state_repository.builders();
        auto plan = PlanBuilder<DeterministicTag, Kind>();
        plan.successors.reserve(trajectory.size() - 1);
        auto source = trajectory.front();
        urd::builder_of(plan.start_node, builders) = materialize(source, repository, caller_state_repository);
        for (const auto& target : trajectory.subspan(1))
        {
            auto& step = urd::builder_of(plan.successors.emplace_back(), builders);
            std::tie(urd::builder_of(step.label, builders), source) =
                find_transition(environment,
                                source,
                                target,
                                action_cost_mode,
                                builders,
                                [&](urd::index<UnextendedState<Kind>> state) { return state == target.state; });
            urd::builder_of(step.node, builders) = materialize(source, repository, caller_state_repository);
        }
        return plan;
    }

    template<TaskKind Kind, SearchNodeConcept<WorkerStateIndex<Kind>> SearchNode>
    static PlanBuilder<DeterministicTag, Kind> extract_total_ordered_plan(WorkerStateIndex<Kind> final_state,
                                                                          std::span<const WorkerSearchSpaceView<Kind, SearchNode>> workers,
                                                                          StateRepository<Kind>& caller_state_repository,
                                                                          CostMode action_cost_mode = CostMode::GENERAL)
    {
        auto trajectory = urd::Sequence<WorkerStateIndex<Kind>> {};
        auto current = final_state;

        while (true)
        {
            trajectory.push_back(current);
            const auto& current_node = search_node(current, workers);
            assert(current_node.parent_state.worker.is_none() == current_node.parent_state.state.is_none());
            if (current_node.parent_state.is_max())
            {
                break;
            }
            current = current_node.parent_state;
        }
        std::reverse(trajectory.begin(), trajectory.end());

        const auto node_of = [&](WorkerStateIndex<Kind> state)
        {
            const auto& node = search_node(state, workers);
            return TrajectoryNode<Kind> { state.state, static_cast<ygg::float_t>(node.g_value), node.accumulators };
        };

        // Each step's transition, cloned out of its worker's pools into the caller's (they outlive the workers).
        auto& builders = caller_state_repository.builders();
        auto plan = PlanBuilder<DeterministicTag, Kind>();
        plan.successors.reserve(trajectory.size() - 1);
        auto source = node_of(trajectory.front());
        urd::builder_of(plan.start_node, builders) = materialize(source, worker(trajectory.front(), workers).state_repository(), caller_state_repository);
        for (size_t i = 1; i < trajectory.size(); ++i)
        {
            auto& environment = worker(trajectory[i - 1], workers).environment();
            const auto& repository = *environment.state_repository();
            const auto& target_repository = worker(trajectory[i], workers).state_repository();
            const auto target_state = target_repository.registered_state(trajectory[i].state);
            const auto target_view = urd::resolve(*target_state, target_repository);
            auto& step = urd::builder_of(plan.successors.emplace_back(), builders);
            std::tie(urd::builder_of(step.label, builders), source) =
                find_transition(environment,
                                source,
                                node_of(trajectory[i]),
                                action_cost_mode,
                                builders,
                                // Both states as interned (canonical), each in its worker's repository.
                                [&](urd::index<UnextendedState<Kind>> state)
                                { return urd::equal_content(urd::resolve(*repository.registered_state(state), repository), target_view); });
            urd::builder_of(step.node, builders) = materialize(source, target_repository, caller_state_repository);
        }
        return plan;
    }

private:
    /// The transition from `source` (its state one of `environment`'s) to `target`'s state, which `is_target` accepts,
    /// generated again: its label, cloned into `builders`, and `target` as it reaches it. It can reach it more cheaply
    /// than `target` says: `source` can have been reached more cheaply after `target` was, and the search have ended
    /// before it expanded `source` again (with a heuristic that overestimates).
    template<TaskKind Kind, typename Builders, std::predicate<urd::index<UnextendedState<Kind>>> IsTarget>
    static std::pair<TransitionVariantBuilder<Kind>, TrajectoryNode<Kind>> find_transition(Environment<DeterministicTag, Kind>& environment,
                                                                                           const TrajectoryNode<Kind>& source,
                                                                                           const TrajectoryNode<Kind>& target,
                                                                                           CostMode action_cost_mode,
                                                                                           Builders& builders,
                                                                                           IsTarget is_target)
    {
        auto& repository = *environment.state_repository();
        const auto source_node = keyed_node<Kind>(source.state, source.g_value, source.accumulators);
        auto result = std::optional<std::pair<TransitionVariantBuilder<Kind>, TrajectoryNode<Kind>>> {};
        environment.for_each_successor(urd::resolve(source_node, repository),
                                       [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                                       {
                                           repository.find(successor);
                                           if (!environment.successor_generator()->applicable(successor, repository, *environment.axiom_evaluator()))
                                               return true;
                                           const auto labeled = repository.insert(successor).release();
                                           const auto& node = urd::built(labeled.node);
                                           const auto g_value = compute_successor_g_value(source.g_value, node.metric, action_cost_mode);
                                           if (g_value > target.g_value || !is_target(urd::resolve(node, repository).state().index()))
                                               return true;
                                           result.emplace(urd::clone(urd::built(labeled.label), builders),
                                                          TrajectoryNode<Kind> { target.state, g_value, Accumulators { node.total_cost, node.total_time } });
                                           return false;
                                       });
        if (!result)
            throw std::logic_error("Plan reconstruction could not reproduce a transition.");
        return std::move(*result);
    }

    template<TaskKind Kind, SearchNodeConcept<WorkerStateIndex<Kind>> SearchNode>
    static const WorkerSearchSpaceView<Kind, SearchNode>& worker(WorkerStateIndex<Kind> state, std::span<const WorkerSearchSpaceView<Kind, SearchNode>> workers)
    {
        const auto index = static_cast<size_t>(state.worker.value);
        assert(index < workers.size());
        return workers[index];
    }

    template<TaskKind Kind, SearchNodeConcept<WorkerStateIndex<Kind>> SearchNode>
    static const SearchNode& search_node(WorkerStateIndex<Kind> state, std::span<const WorkerSearchSpaceView<Kind, SearchNode>> workers)
    { return worker(state, workers).search_node(state.state); }

    /// `node`, its state one of `repository`, as a node of the caller's repository, built.
    template<TaskKind Kind>
    static UnextendedNodeBuilder<Kind>
    materialize(const TrajectoryNode<Kind>& node, const StateRepository<Kind>& repository, StateRepository<Kind>& caller_repository)
    {
        return UnextendedNodeBuilder<Kind> { .state = caller_repository.insert(urd::resolve(*repository.registered_state(node.state), repository)),
                                             .metric = node.g_value,
                                             .total_cost = node.accumulators.total_cost,
                                             .total_time = node.accumulators.total_time };
    }
};

}

#endif
