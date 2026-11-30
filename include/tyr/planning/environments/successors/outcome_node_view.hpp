// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_VIEW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/successors/outcome_node_builder.hpp"
#include "tyr/planning/environments/successors/outcome_node_data.hpp"
#include "tyr/planning/nodes/node_view.hpp"

#include <urd/elements/view.hpp>

/// One outcome of a transition, listed with its probability: its node, its probability, whether it fails and its reward.
template<::tyr::planning::ChanceEnvironment E, ::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::OutcomeNode<E, Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto node() const noexcept { return self().template member<&urd::record_of<V>::node>(); }

    [[nodiscard]] auto probability() const noexcept { return self().template member<&urd::record_of<V>::probability>(); }

    [[nodiscard]] auto failed() const noexcept { return self().template member<&urd::record_of<V>::failed>(); }

    /// What reaching it earns (PPDDL): the change of the task's (reward) (its goal reward is the task's: goal_reward).
    [[nodiscard]] auto reward() const noexcept { return self().template member<&urd::record_of<V>::reward>(); }
};

#endif
