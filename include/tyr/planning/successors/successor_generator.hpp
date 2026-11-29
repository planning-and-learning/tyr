// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_HPP_
#define TYR_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"

#include <concepts>
#include <functional>
#include <optional>
#include <type_traits>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{

/// The binding is present exactly when status is APPLICABLE and borrows the task repository.
struct ActionBindingResult
{
    ActionBindingStatus status = ActionBindingStatus::INAPPLICABLE;
    std::optional<formalism::ActionRowView> binding;
};

/// What applicability reads of a node's state: the storages of `state`, the node's state unpacked (node.state().unpack(),
/// kept by the caller: the context borrows it), the node's metric its auxiliary value.
template<TaskKind Kind>
StateContext<Kind> state_context_of(const NodeBuilderView<Kind>& node, const std::type_identity_t<StateBuilderView<Kind>>& state)
{ return StateContext<Kind>(*node.context().task(), state, node.metric()); }

/// Not of an unpacked state that goes with the call.
template<TaskKind Kind>
StateContext<Kind> state_context_of(const NodeBuilderView<Kind>& node, std::type_identity_t<SharedStateBuilderView<Kind>>&& state) = delete;

/// Whether a node's state is registered: it has its key (a registered source lets its repository store a registered
/// successor as a delta to it).
template<TaskKind Kind>
bool is_registered(const NodeBuilderView<Kind>& node)
{ return !node.pack().state.is_none(); }

}

#endif
