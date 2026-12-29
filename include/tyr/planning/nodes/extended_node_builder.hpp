// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_EXTENDED_NODE_BUILDER_HPP_
#define TYR_PLANNING_NODES_EXTENDED_NODE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/unextended_node_builder.hpp"
#include "tyr/planning/states/extended_state_builder.hpp"

#include <optional>
#include <urd/elements/children.hpp>
#include <urd/elements/pack.hpp>

namespace urd
{

/// An extended node (a builder only: stored nowhere): the node it extends, shared, not copied (valid as long as the node
/// given to AxiomEvaluator::extend is), and its state, extended.
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::ExtendedNode<Kind>, C>
{
    /// Both none in an empty builder only.
    std::optional<urd::shared_view<::tyr::planning::UnextendedNode<Kind>, C, builder<::tyr::planning::UnextendedNode<Kind>, C>>> unextended;
    std::optional<urd::owning_view<::tyr::planning::ExtendedState<Kind>, C, builder<::tyr::planning::ExtendedState<Kind>, C>>> state;

    using fields = urd::Fields<urd::field<"unextended", &builder::unextended>, urd::field<"state", &builder::state>>;
};

}  // namespace urd

#endif
