// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_builder.hpp"
#include "tyr/planning/environments/successors/outcome_node_builder.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{
/// The builder of a successor whose outcomes nature picks directly (a builder only: stored nowhere): its label, a built
/// child (its binding interned, or a row built: a borrowed binding copied), and its outcomes, each a built child (a
/// builder from the repository's pool); none until given. Generating a successor makes them, their states state
/// builders of the repository it is written into, registered or not.
template<::tyr::planning::OutcomeEnvironment E, ::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::Successor<E, Kind>, C>
{
    urd::child<::tyr::planning::TransitionVariant, C> label;
    urd::Store<urd::sequence<urd::child<::tyr::planning::OutcomeNode<E, Kind>, C>>> outcomes;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"label", &builder::label>, urd::field<"outcomes", &builder::outcomes>> {}; }
};
}

#endif
