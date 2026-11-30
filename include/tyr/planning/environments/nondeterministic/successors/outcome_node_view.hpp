// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_NONDETERMINISTIC_SUCCESSORS_OUTCOME_NODE_VIEW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_NONDETERMINISTIC_SUCCESSORS_OUTCOME_NODE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_builder.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_data.hpp"
#include "tyr/planning/nodes/node_view.hpp"

#include <urd/elements/view.hpp>

/// One outcome of a transition in the nondeterministic environment, listed without a probability: its node, whether it fails and its reward.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::OutcomeNode<::tyr::planning::NondeterministicTag, Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto node() const noexcept { return self().template member<&urd::record_of<V>::node>(); }

    [[nodiscard]] auto failed() const noexcept { return self().template member<&urd::record_of<V>::failed>(); }

    /// What reaching it earns (PPDDL): the change of the task's (reward).
    [[nodiscard]] auto reward() const noexcept { return self().template member<&urd::record_of<V>::reward>(); }
};

#endif
