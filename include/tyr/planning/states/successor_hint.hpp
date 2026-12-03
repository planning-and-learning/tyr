// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_SUCCESSOR_HINT_HPP_
#define TYR_PLANNING_STATES_SUCCESSOR_HINT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/state_delta.hpp"

#include <concepts>
#include <optional>
#include <urd/elements/builder.hpp>
#include <urd/elements/index.hpp>

namespace tyr::planning
{

/// A successor state's parent and its exact changes from it: a hint to the state repository's find and insert, by which
/// each pool of a state's storages looks the successor's up and stores it as a difference to the parent's, where it can
/// (urd's find_built and insert_built with hints). The parent is registered in the same storage: StateRepository::find and
/// insert of a successor's state make it from the state's parent and changes.
template<TaskKind Kind>
struct SuccessorHint
{
    /// The parent's record: its storages' keys.
    const urd::data<State<Kind>>* parent;
    /// The parent's builder (the one its view reads, which outlives a view converted for the hint): its derived atoms,
    /// which a successor's are compared with.
    const urd::builder<State<Kind>, StateRepository<Kind>>* parent_state;
    /// The exact changes from the parent: its fluent facts' and numeric values'.
    const StateDelta* delta;
};

}

#endif
