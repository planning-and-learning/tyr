// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_data.hpp"
#include "tyr/planning/nodes/node_builder.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include <optional>
#include <stdexcept>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/handle.hpp>
#include <urd/elements/index.hpp>
#include <variant>

namespace urd
{
/// The builder of a deterministic transition's successor as the environment writes it from a node: its label (the
/// transition, built in place, or a stored one's key) and its node (built: its state a state builder of the node's
/// repository, neither closed under the axioms nor registered, its parent the node's state, and what its plan
/// accumulated).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::Successor<::tyr::DeterministicTag, Kind>, C>
{
    urd::key<::tyr::planning::Successor<::tyr::DeterministicTag, Kind>> index;
    urd::built_t<urd::index<::tyr::planning::TransitionVariant>, C> label;
    urd::built_t<urd::index<::tyr::planning::Node<Kind>>, C> node;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"label", &builder::label>, urd::field<"node", &builder::node>> {}; }
};
}

namespace tyr::planning
{

/// The state of a deterministic successor: its node's, a builder (std::invalid_argument where none is left: making a node
/// of it, or the search taking its state, consumed it).
template<TaskKind Kind>
urd::builder<State<Kind>, StateRepository<Kind>>& state_of(SuccessorBuilder<DeterministicTag, Kind>& successor)
{
    const auto* node = std::get_if<urd::built_child<Node<Kind>, StateRepository<Kind>>>(&successor.node);
    if (node == nullptr || !*node)
        throw std::invalid_argument("successors: the successor has no node: making a node of it consumed it.");
    const auto* state = std::get_if<urd::built_child<State<Kind>, StateRepository<Kind>>>(&(*node)->state);
    if (state == nullptr || !*state)
        throw std::invalid_argument("successors: the successor's state was taken: making a node of it consumed it.");
    return **state;
}

/// What a deterministic successor's plan accumulated: its node's.
template<TaskKind Kind>
Accumulators accumulators_of(const SuccessorBuilder<DeterministicTag, Kind>& successor)
{
    const auto& node = urd::built(successor.node);
    return Accumulators { node.total_cost, node.total_time };
}

}

#endif
