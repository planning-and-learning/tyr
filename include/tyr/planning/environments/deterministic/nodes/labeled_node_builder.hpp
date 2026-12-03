// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_LABELED_NODE_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_LABELED_NODE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_data.hpp"
#include "tyr/planning/nodes/node_builder.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{
/// The builder of a labeled node (its index set where it is interned): its label (a stored transition, or one built)
/// and its node, each a child (interned, or built: the functions that make labeled nodes make their nodes
/// built, builders of the repository's pool).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::LabeledNode<Kind>, C>
{
    urd::key<::tyr::planning::LabeledNode<Kind>> index;
    urd::built_t<urd::index<::tyr::planning::TransitionVariant>, C> label;
    urd::built_t<urd::index<::tyr::planning::Node<Kind>>, C> node;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"label", &builder::label>, urd::field<"node", &builder::node>> {}; }
};
}

#endif
