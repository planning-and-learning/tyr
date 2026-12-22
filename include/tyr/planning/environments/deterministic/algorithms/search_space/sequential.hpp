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
#include "tyr/planning/successors/transition_view.hpp"

#include <algorithm>
#include <cassert>
#include <optional>
#include <stdexcept>
#include <urd/elements/clone.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::planning
{

/// The nodes from the start to `final_node`, kept by their states' keys (keyed_node): each search node's state and g
/// value, followed through its parents.
template<TaskKind Kind, SearchNodeConcept<urd::index<State<Kind>>> SearchNode>
NodeList<Kind> extract_node_trajectory(const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes,
                                       const SearchNode& final_search_node,
                                       const NodeBuilder<Kind>& final_node)
{
    auto trajectory = NodeList<Kind> {};
    trajectory.push_back(final_node);

    auto cur_search_node = &final_search_node;
    while (cur_search_node->parent_state != urd::index<State<Kind>>())
    {
        const auto parent_state_index = cur_search_node->parent_state;

        cur_search_node = &search_nodes.at(ygg::uint_t(cur_search_node->parent_state.value));

        trajectory.push_back(keyed_node<Kind>(parent_state_index, cur_search_node->g_value, cur_search_node->accumulators));
    }

    std::reverse(trajectory.begin(), trajectory.end());

    return trajectory;
}

/// The plan along a node trajectory: its start node the trajectory's first, built (built_node), and each step the successor that reproduces the next node,
/// labeled by its transition (its own label: a search stores no transition). A node reached more cheaply after its
/// children were (a search can end before it expands it again) makes the plan cheaper than the children's nodes say.
template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
extract_plan(Environment<DeterministicTag, Kind>& environment, const NodeList<Kind>& node_trajectory, CostMode action_cost_mode = CostMode::GENERAL)
{
    assert(!node_trajectory.empty());

    auto& state_repository = *environment.state_repository();
    auto& axiom_evaluator = *environment.axiom_evaluator();
    auto& successor_generator = *environment.successor_generator();
    auto plan = PlanBuilder<DeterministicTag, Kind>();
    urd::builder_of(plan.start_node, state_repository.builders()) = built_node<Kind>(urd::resolve(node_trajectory.front(), std::as_const(state_repository)));
    plan.successors.reserve(node_trajectory.size() - 1);
    auto source = node_trajectory.front();

    for (size_t i = 1; i < node_trajectory.size(); ++i)
    {
        // The node the search expanded: its stored state (its numbers canonical, prepare_for_insert), not the builder a
        // step leaves, so each step reproduces the search's metric.
        const auto cur_view = urd::resolve(source, std::as_const(state_repository));
        auto reached_node = std::optional<NodeBuilder<Kind>> {};
        auto& next = plan.successors.emplace_back();
        environment.for_each_successor(cur_view,
                                       [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                                       {
                                           state_repository.find(successor);
                                           axiom_evaluator.extend(successor, state_repository);
                                           if (!successor_generator.applicable(successor, state_repository))
                                               return true;
                                           auto labeled = state_repository.insert(successor);
                                           auto& node = urd::built(labeled.node);
                                           node.metric = compute_successor_g_value(cur_view.metric(), node.metric, action_cost_mode);
                                           // The node the search reached: its state and its path value (it keeps no more of a node).
                                           const auto reached = urd::resolve(node, std::as_const(state_repository));
                                           const auto target = urd::resolve(node_trajectory[i], std::as_const(state_repository));
                                           if (reached.state().index() != target.state().index() || reached.metric() > target.metric())
                                               return true;
                                           reached_node =
                                               keyed_node<Kind>(target.state().index(), node.metric, Accumulators { node.total_cost, node.total_time });
                                           urd::builder_of(next, state_repository.builders()) = std::move(labeled);
                                           return false;
                                       });
        if (!reached_node)
            throw std::logic_error("Plan reconstruction could not reproduce a transition.");
        source = std::move(*reached_node);
    }

    return plan;
}

template<TaskKind Kind, SearchNodeConcept<urd::index<State<Kind>>> SearchNode>
inline PlanBuilder<DeterministicTag, Kind> extract_total_ordered_plan(Environment<DeterministicTag, Kind>& environment,
                                                                      const SearchNode& final_search_node,
                                                                      const NodeBuilder<Kind>& final_node,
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
                                                                          const NodeBuilder<Kind>& final_node,
                                                                          const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes,
                                                                          CostMode action_cost_mode = CostMode::GENERAL)
    { return planning::extract_total_ordered_plan(environment, final_search_node, final_node, search_nodes, action_cost_mode); }
};

}

#endif
