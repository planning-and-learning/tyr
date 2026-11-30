// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_SPACE_SEQUENTIAL_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_SPACE_SEQUENTIAL_HPP_

#include "tyr/planning/environments/deterministic/algorithms/search_space/search_node.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_builder.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/node_concepts.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/transition_label.hpp"

#include <algorithm>
#include <cassert>
#include <urd/elements/clone.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::planning
{

/// The nodes from the start to `final_node`, packed: each search node's state and g value, followed through its parents.
template<TaskKind Kind, SearchNodeConcept<urd::index<State<Kind>>> SearchNode>
NodeRecordList<Kind> extract_node_trajectory(const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes,
                                             const SearchNode& final_search_node,
                                             const urd::data<Node<Kind>>& final_node)
{
    auto trajectory = NodeRecordList<Kind> {};
    trajectory.push_back(final_node);

    auto cur_search_node = &final_search_node;
    while (cur_search_node->parent_state != urd::index<State<Kind>>())
    {
        const auto parent_state_index = cur_search_node->parent_state;

        cur_search_node = &search_nodes.at(ygg::uint_t(cur_search_node->parent_state.value));

        trajectory.push_back(urd::data<Node<Kind>>(parent_state_index, cur_search_node->g_value));
    }

    std::reverse(trajectory.begin(), trajectory.end());

    return trajectory;
}

/// The plan along a node trajectory: its start node unpacked, and each step the successor that reproduces the next node,
/// labeled by its transition, stored (the only transitions a search stores).
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
extract_plan(Environment<DeterministicTag, Kind>& environment, const NodeRecordList<Kind>& node_trajectory, CostMode action_cost_mode = CostMode::GENERAL)
{
    assert(!node_trajectory.empty());

    auto& state_repository = *environment.state_repository();
    auto& axiom_evaluator = *environment.axiom_evaluator();
    auto& successor_generator = *environment.successor_generator();
    auto plan = PlanBuilder<DeterministicTag, Kind>();
    // The start node's accumulators those of its path value (a search keeps no more of a node).
    auto start = urd::data<Node<Kind>>(node_trajectory.front().state,
                                       node_trajectory.front().metric,
                                       search_accumulators(*successor_generator.task(), node_trajectory.front().metric));
    urd::builder_of(plan.start_node, state_repository.builders()) = urd::clone(urd::record(urd::resolve(start, std::as_const(state_repository)).unpack()));
    plan.labeled_succ_nodes.reserve(node_trajectory.size() - 1);

    for (size_t i = 1; i < node_trajectory.size(); ++i)
    {
        const auto& cur_node = urd::built(plan.labeled_succ_nodes.empty() ? plan.start_node : urd::built(plan.labeled_succ_nodes.back()).node);
        const auto cur_view = urd::resolve(cur_node, std::as_const(state_repository));
        [[maybe_unused]] auto found = false;
        auto& next = plan.labeled_succ_nodes.emplace_back();
        environment.for_each_successor(cur_view,
                                       [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                                       {
                                           state_repository.find(successor);
                                           axiom_evaluator.extend(successor);
                                           if (!successor_generator.applicable(successor))
                                               return true;
                                           auto labeled = state_repository.insert(successor);
                                           auto& node = urd::built(labeled.node);
                                           node.metric = compute_successor_g_value(cur_view.metric(), node.metric, action_cost_mode);
                                           // The node the search reached: its state and its path value (it keeps no more of a node).
                                           const auto packed = urd::resolve(node, std::as_const(state_repository)).pack();
                                           if (packed.state != node_trajectory[i].state || !urd::EqualTo<> {}(packed.metric, node_trajectory[i].metric))
                                               return true;
                                           urd::builder_of(next, state_repository.builders()) = std::move(labeled);
                                           found = true;
                                           return false;
                                       });
        assert(found);
    }

    return plan;
}

template<TaskKind Kind, SearchNodeConcept<urd::index<State<Kind>>> SearchNode>
inline PlanBuilder<DeterministicTag, Kind> extract_total_ordered_plan(Environment<DeterministicTag, Kind>& environment,
                                                                      const SearchNode& final_search_node,
                                                                      const urd::data<Node<Kind>>& final_node,
                                                                      const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes,
                                                                      CostMode action_cost_mode = CostMode::GENERAL)
{
    const auto node_trajectory = extract_node_trajectory<Kind>(search_nodes, final_search_node, final_node);
    return extract_plan(environment, node_trajectory, action_cost_mode);
}

template<>
struct PlanReconstructionPolicy<SequentialSearch>
{
    template<TaskKind Kind, SearchNodeConcept<urd::index<State<Kind>>> SearchNode>
    static PlanBuilder<DeterministicTag, Kind> extract_total_ordered_plan(Environment<DeterministicTag, Kind>& environment,
                                                                          const SearchNode& final_search_node,
                                                                          const urd::data<Node<Kind>>& final_node,
                                                                          const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes,
                                                                          CostMode action_cost_mode = CostMode::GENERAL)
    { return planning::extract_total_ordered_plan(environment, final_search_node, final_node, search_nodes, action_cost_mode); }
};

}

#endif
