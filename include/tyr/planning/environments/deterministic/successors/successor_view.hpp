// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_VIEW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/view.hpp>

/// A deterministic transition's successor: its label (a transition view) and its node.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::Successor<::tyr::DeterministicTag, Kind>, V>
{
    [[nodiscard]] auto label() const noexcept { return member<&record_of<V>::label>(*this); }

    [[nodiscard]] auto node() const noexcept { return member<&record_of<V>::node>(*this); }
};

#endif
