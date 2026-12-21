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
#include <span>
#include <stdexcept>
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
                          const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes,
                          size_t state_index_divisor = 1) :
        m_environment(&environment),
        m_search_nodes(&search_nodes),
        m_state_index_divisor(state_index_divisor)
    {
    }

    /// The worker's environment: what generates its nodes' successors, over its services.
    [[nodiscard]] Environment<DeterministicTag, Kind>& environment() const noexcept { return *m_environment; }

    [[nodiscard]] StateRepository<Kind>& state_repository() const noexcept { return *m_environment->state_repository(); }

    [[nodiscard]] const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes() const noexcept { return *m_search_nodes; }

    [[nodiscard]] const SearchNode& search_node(urd::index<State<Kind>> state) const
    {
        assert(m_state_index_divisor > 0);
        const auto index = static_cast<size_t>(ygg::uint_t(state.value)) / m_state_index_divisor;
        assert(index < m_search_nodes->size());
        return (*m_search_nodes)[index];
    }

private:
    Environment<DeterministicTag, Kind>* m_environment;
    const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>* m_search_nodes;
    size_t m_state_index_divisor;
};

/// A state of a plan's trajectory, registered in a state repository, with its path's cost and accumulators.
template<TaskKind Kind>
struct TrajectoryNode
{
    urd::index<State<Kind>> state;
    ygg::float_t g_value;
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
        auto& repository = *environment.state_repository();
        auto& generator = *environment.successor_generator();
        auto& axiom_evaluator = *environment.axiom_evaluator();
        auto& builders = caller_state_repository.builders();
        const auto materialize = [&](const TrajectoryNode<Kind>& node)
        {
            return NodeBuilder<Kind> { .state = caller_state_repository.insert(urd::resolve(*repository.registered_state(node.state), repository)),
                                       .metric = node.g_value,
                                       .total_cost = node.accumulators.total_cost,
                                       .total_time = node.accumulators.total_time };
        };

        auto plan = PlanBuilder<DeterministicTag, Kind>();
        urd::builder_of(plan.start_node, builders) = materialize(trajectory.front());
        for (size_t i = 1; i < trajectory.size(); ++i)
        {
            const auto& source = trajectory[i - 1];
            const auto& target = trajectory[i];
            const auto source_node = keyed_node<Kind>(source.state, source.g_value, source.accumulators);
            auto found = false;
            environment.for_each_successor(urd::resolve(source_node, repository),
                                           [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                                           {
                                               repository.find(successor);
                                               axiom_evaluator.extend(successor, repository);
                                               if (!generator.applicable(successor, repository))
                                                   return true;
                                               const auto labeled = repository.insert(successor);
                                               const auto& node = urd::built(labeled.node);
                                               if (compute_successor_g_value(source.g_value, node.metric, action_cost_mode) != target.g_value
                                                   || urd::resolve(node, repository).state().index() != target.state)
                                                   return true;
                                               auto& step = urd::builder_of(plan.successors.emplace_back(), builders);
                                               urd::builder_of(step.label, builders) = urd::clone(urd::built(labeled.label), builders);
                                               urd::builder_of(step.node, builders) = materialize(target);
                                               found = true;
                                               return false;
                                           });
            if (!found)
                throw std::logic_error("Plan reconstruction could not reproduce a transition.");
        }
        return plan;
    }

    template<TaskKind Kind, SearchNodeConcept<WorkerStateIndex<Kind>> SearchNode>
    static PlanBuilder<DeterministicTag, Kind> extract_total_ordered_plan(WorkerStateIndex<Kind> final_state,
                                                                          std::span<const WorkerSearchSpaceView<Kind, SearchNode>> workers,
                                                                          StateRepository<Kind>& caller_state_repository,
                                                                          CostMode action_cost_mode = CostMode::GENERAL)
    {
        auto trajectory = urd::Store<urd::sequence<WorkerStateIndex<Kind>>> {};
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

        // Each step's transition, cloned out of its worker's pools into the caller's (they outlive the workers).
        auto labels = urd::Store<urd::sequence<TransitionVariantBuilder<Kind>>> {};
        labels.reserve(trajectory.size() - 1);

        for (size_t i = 1; i < trajectory.size(); ++i)
        {
            const auto& source_worker = worker(trajectory[i - 1], workers);
            const auto& source_search_node = search_node(trajectory[i - 1], workers);
            const auto& target_search_node = search_node(trajectory[i], workers);
            const auto target_state = worker(trajectory[i], workers).state_repository().registered_state(trajectory[i].state);
            const auto target_view = urd::resolve(*target_state, worker(trajectory[i], workers).state_repository());

            // The successor in the source worker's environment that reproduces the transition.
            auto& environment = source_worker.environment();
            auto& generator = *environment.successor_generator();
            auto& repository = *environment.state_repository();
            auto& axiom_evaluator = *environment.axiom_evaluator();
            const auto source_node = keyed_node<Kind>(trajectory[i - 1].state, source_search_node.g_value, source_search_node.accumulators);
            const auto source_view = urd::resolve(source_node, repository);
            auto found = false;
            environment.for_each_successor(source_view,
                                           [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                                           {
                                               repository.find(successor);
                                               axiom_evaluator.extend(successor, repository);
                                               if (!generator.applicable(successor, repository))
                                                   return true;
                                               const auto labeled = repository.insert(successor);
                                               const auto& node = urd::built(labeled.node);
                                               const auto g_value = compute_successor_g_value(source_search_node.g_value, node.metric, action_cost_mode);
                                               if (g_value != target_search_node.g_value)
                                                   return true;
                                               // Both states as interned (canonical), each in its worker's repository.
                                               const auto state = repository.registered_state(urd::resolve(node, repository).state().index());
                                               if (!urd::equal_content(urd::resolve(*state, repository), target_view))
                                                   return true;
                                               labels.push_back(urd::clone(urd::built(labeled.label), caller_state_repository.builders()));
                                               found = true;
                                               return false;
                                           });
            if (!found)
                throw std::logic_error("Plan reconstruction could not reproduce a worker transition.");
        }

        auto plan = PlanBuilder<DeterministicTag, Kind>();
        urd::builder_of(plan.start_node, caller_state_repository.builders()) = materialize(trajectory.front(), workers, caller_state_repository);
        plan.successors.reserve(labels.size());
        for (size_t i = 0; i < labels.size(); ++i)
        {
            auto& labeled = urd::builder_of(plan.successors.emplace_back(), caller_state_repository.builders());
            urd::builder_of(labeled.label, caller_state_repository.builders()) = std::move(labels[i]);
            urd::builder_of(labeled.node, caller_state_repository.builders()) = materialize(trajectory[i + 1], workers, caller_state_repository);
        }

        return plan;
    }

private:
    template<TaskKind Kind, SearchNodeConcept<WorkerStateIndex<Kind>> SearchNode>
    static const WorkerSearchSpaceView<Kind, SearchNode>& worker(WorkerStateIndex<Kind> state, std::span<const WorkerSearchSpaceView<Kind, SearchNode>> workers)
    {
        const auto index = static_cast<size_t>(ygg::uint_t(state.worker.value));
        assert(index < workers.size());
        return workers[index];
    }

    template<TaskKind Kind, SearchNodeConcept<WorkerStateIndex<Kind>> SearchNode>
    static const SearchNode& search_node(WorkerStateIndex<Kind> state, std::span<const WorkerSearchSpaceView<Kind, SearchNode>> workers)
    { return worker(state, workers).search_node(state.state); }

    /// A worker's state as a node of the caller's repository, built: the state registered there (the builder its insert
    /// gives), its g value and its accumulators.
    template<TaskKind Kind, SearchNodeConcept<WorkerStateIndex<Kind>> SearchNode>
    static NodeBuilder<Kind>
    materialize(WorkerStateIndex<Kind> state, std::span<const WorkerSearchSpaceView<Kind, SearchNode>> workers, StateRepository<Kind>& caller_repository)
    {
        const auto& owner = worker(state, workers);
        const auto source_state = owner.state_repository().registered_state(state.state);
        auto target_state = caller_repository.insert(urd::resolve(*source_state, owner.state_repository()));
        const auto& node = search_node(state, workers);
        return NodeBuilder<Kind> { .state = std::move(target_state),
                                   .metric = static_cast<ygg::float_t>(node.g_value),
                                   .total_cost = node.accumulators.total_cost,
                                   .total_time = node.accumulators.total_time };
    }
};

}

#endif
