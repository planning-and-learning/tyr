// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_DISTRIBUTION_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_DISTRIBUTION_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/successors/outcome_node_builder.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{
/// The builder of a distribution (a builder only: stored nowhere): its outcomes, each a built child (a builder from the
/// repository's pool, as generating a successor makes them).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::Distribution<Kind>, C>
{
    urd::Store<urd::sequence<urd::child<::tyr::planning::OutcomeNode<::tyr::GeneralTag, Kind>, C>>> outcomes;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"outcomes", &builder::outcomes>> {}; }
};
}

#endif
