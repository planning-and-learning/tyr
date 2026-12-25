// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_VIEW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_view.hpp"
#include "tyr/planning/environments/successors/outcome_node_view.hpp"
#include "tyr/planning/environments/successors/successor_builder.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <urd/elements/view.hpp>

/// A successor whose outcomes nature picks directly: its label and its outcomes.
template<::tyr::planning::OutcomeEnvironment E, ::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::Successor<E, Kind>, V>
{
    [[nodiscard]] auto label() const noexcept { return member<&record_of<V>::label>(*this); }

    [[nodiscard]] auto outcomes() const noexcept { return member<&record_of<V>::outcomes>(*this); }
};

#endif
