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
#include "tyr/planning/successors/transition_label.hpp"

#include <algorithm>
#include <cassert>
#include <span>
#include <stdexcept>
#include <urd/elements/clone.hpp>
#include <urd/elements/content.hpp>
#include <urd/elements/equal_to.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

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

template<>
struct PlanReconstructionPolicy<ParallelSearch>
{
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

        // Each step's transition, its binding interned into the task's repository: the workers' repositories store their
        // own transitions, the plan's are the caller's.
        auto labels = std::vector<urd::data<Transition>> {};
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
            const auto source_record =
                urd::data<Node<Kind>>(trajectory[i - 1].state, source_search_node.g_value, source_search_node.accumulators);
            auto source_node = urd::clone(urd::record(urd::resolve(source_record, std::as_const(repository)).unpack()));
            const auto source_view = urd::resolve(source_node, repository);
            auto found = false;
            environment.for_each_successor(source_view,
                                           [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                                           {
                                               repository.find(successor);
                                               axiom_evaluator.extend(successor);
                                               if (!generator.applicable(successor))
                                                   return true;
                                               const auto labeled = repository.insert(successor);
                                               const auto& node = urd::built(labeled.node);
                                               const auto g_value = compute_successor_g_value(source_search_node.g_value, node.metric, action_cost_mode);
                                               if (g_value != target_search_node.g_value)
                                                   return true;
                                               // Both states as interned (canonical), each in its worker's repository.
                                               const auto state = repository.registered_state(urd::resolve(node, repository).pack().state);
                                               if (!urd::equal_content(urd::resolve(*state, repository), target_view))
                                                   return true;
                                               const auto label = urd::resolve(std::get<urd::key_t<Transition>>(labeled.label), std::as_const(repository));
                                               auto& kept = labels.emplace_back();
                                               kept.kind = label.kind();
                                               kept.open = label.open();
                                               if (const auto binding = label.binding())
                                                   kept.binding = binding->index();
                                               found = true;
                                               return false;
                                           });
            if (!found)
                throw std::logic_error("Plan reconstruction could not reproduce a worker transition.");
        }

        auto plan = PlanBuilder<DeterministicTag, Kind>();
        urd::builder_of(plan.start_node, caller_state_repository.builders()) =
            urd::clone(*caller_state_repository.unpack(materialize(trajectory.front(), workers, caller_state_repository)));
        plan.labeled_succ_nodes.reserve(labels.size());
        for (size_t i = 0; i < labels.size(); ++i)
        {
            auto& labeled = urd::builder_of(plan.labeled_succ_nodes.emplace_back(), caller_state_repository.builders());
            labeled.label = caller_state_repository.insert(labels[i]).first.index();
            urd::builder_of(labeled.node, caller_state_repository.builders()) =
                urd::clone(*caller_state_repository.unpack(materialize(trajectory[i + 1], workers, caller_state_repository)));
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

    /// A worker's state as a packed node of the caller's repository: the state registered there, and its g value.
    template<TaskKind Kind, SearchNodeConcept<WorkerStateIndex<Kind>> SearchNode>
    static urd::data<Node<Kind>>
    materialize(WorkerStateIndex<Kind> state, std::span<const WorkerSearchSpaceView<Kind, SearchNode>> workers, StateRepository<Kind>& caller_repository)
    {
        const auto& owner = worker(state, workers);
        const auto source_state = owner.state_repository().registered_state(state.state);
        const auto target_state = caller_repository.insert(urd::resolve(*source_state, owner.state_repository()));
        return urd::data<Node<Kind>>(target_state->index, search_node(state, workers).g_value);
    }
};

}

#endif
