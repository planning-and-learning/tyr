// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_builder.hpp"
#include "tyr/planning/environments/successors/outcome_node_builder.hpp"
#include "tyr/planning/environments/successors/successor_data.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <vector>

namespace urd
{
/// The builder of a successor whose outcomes nature picks directly: its label, a child (interned, or built: its binding
/// interned, or a row built: a borrowed binding copied), and its outcomes, each a child (interned, or built: a builder
/// from the repository's pool); none until given. Generating a successor makes its label and outcomes built (builders of
/// the repository's pools), their states state builders of the node's repository, registered or not.
template<::tyr::planning::OutcomeEnvironment E, ::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::Successor<E, Kind>, C>
{
    urd::key<::tyr::planning::Successor<E, Kind>> index;
    urd::built_t<urd::index<::tyr::planning::TransitionVariant>, C> label;
    urd::built_t<urd::flat_vector<urd::index<::tyr::planning::OutcomeNode<E, Kind>>>, C> outcomes;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"label", &builder::label>, urd::field<"outcomes", &builder::outcomes>> {}; }
};
}

#endif
