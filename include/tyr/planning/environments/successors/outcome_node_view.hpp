// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_VIEW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/successors/outcome_node_builder.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"

#include <urd/elements/view.hpp>

/// One outcome of a transition, listed with its probability: its node, its probability and whether it fails (what reaching it earns: reward).
template<::tyr::ChanceEnvironment E, ::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::OutcomeNode<E, Kind>, V>
{
    [[nodiscard]] auto node() const noexcept { return member<&record_of<V>::node>(*this); }

    [[nodiscard]] auto probability() const noexcept { return member<&record_of<V>::probability>(*this); }

    [[nodiscard]] auto failed() const noexcept { return member<&record_of<V>::failed>(*this); }
};

#endif
