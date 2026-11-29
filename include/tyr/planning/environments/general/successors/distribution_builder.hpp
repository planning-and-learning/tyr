// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_DISTRIBUTION_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_DISTRIBUTION_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/general/successors/distribution_data.hpp"
#include "tyr/planning/environments/successors/outcome_node_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <vector>

namespace urd
{
/// The builder of a distribution: its outcomes, each a child (interned, or built: a builder from the repository's pool,
/// as generating a successor makes them).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::Distribution<Kind>, C>
{
    urd::key<::tyr::planning::Distribution<Kind>> index;
    urd::built_t<urd::flat_vector<urd::index<::tyr::planning::OutcomeNode<::tyr::planning::GeneralTag, Kind>>>, C> outcomes;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"outcomes", &builder::outcomes>> {}; }
};
}

#endif
