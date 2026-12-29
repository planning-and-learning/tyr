// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_UNEXTENDED_NODE_BUILDER_HPP_
#define TYR_PLANNING_NODES_UNEXTENDED_NODE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// The builder of a search node (a builder only: stored nowhere): its state a child (urd::child: interned, its key; built,
/// its builder held by its handle, registered or not; or a record of its own; none until one is given), its metric and
/// its accumulators. The functions that make nodes make them with their states built (state builders of their
/// repository's pool); a node kept apart from them holds its state's key (keyed_node).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::UnextendedNode<Kind>, C>
{
    urd::child<::tyr::planning::UnextendedState<Kind>, C> state;
    ygg::float_t metric;
    ygg::float_t total_cost;
    ygg::float_t total_time;

    using fields = urd::Fields<urd::field<"state", &builder::state>,
                               urd::field<"metric", &builder::metric>,
                               urd::field<"total_cost", &builder::total_cost>,
                               urd::field<"total_time", &builder::total_time>>;
};
}

namespace tyr::planning
{
/// A node that holds its state by its key (a registered state): what is kept of a node apart from the search that made it
/// (a start node, a goal node, a step of a trajectory).
template<TaskKind Kind>
UnextendedNodeBuilder<Kind> keyed_node(urd::index<UnextendedState<Kind>> state, ygg::float_t metric, Accumulators accumulators = {})
{ return UnextendedNodeBuilder<Kind> { .state = state, .metric = metric, .total_cost = accumulators.total_cost, .total_time = accumulators.total_time }; }

/// The node a view of one reads, kept beyond it: its state by its key (registered), its metric and its accumulators.
template<TaskKind Kind, typename V>
UnextendedNodeBuilder<Kind> keyed_node(const V& node)
{ return keyed_node<Kind>(node.state().index(), node.metric(), node.accumulators()); }

/// The node of `state` (a view of it: registered, or being built), with metric `metric` and accumulators `accumulators`:
/// the state copied into a builder of its repository's pool, its index as it is. A source the successor generator reads,
/// of a state no node holds.
template<TaskKind Kind, UnextendedStateViewConcept<Kind> S>
UnextendedNodeBuilder<Kind> node(const S& state, ygg::float_t metric = 0, Accumulators accumulators = {})
{
    auto built = state.context().state_builder();
    built->assign(state);
    return UnextendedNodeBuilder<Kind> { .state = std::move(built),
                                         .metric = metric,
                                         .total_cost = accumulators.total_cost,
                                         .total_time = accumulators.total_time };
}

/// The node a view of one reads (its state registered), its state built: the registered state's builder from the node's
/// repository (its index kept), its metric and its accumulators. What a plan holds: every node of a plan built.
template<TaskKind Kind, typename V>
UnextendedNodeBuilder<Kind> built_node(const V& node)
{
    return UnextendedNodeBuilder<Kind> { .state = node.context().registered_state(node.state().index()),
                                         .metric = node.metric(),
                                         .total_cost = node.total_cost(),
                                         .total_time = node.total_time() };
}
}

#endif
