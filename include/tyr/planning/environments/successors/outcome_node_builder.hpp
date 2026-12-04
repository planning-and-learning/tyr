// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_builder.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// The builder of an outcome listed with its probability (a builder only: stored nowhere): its node, a child (built:
/// generating a successor makes it a builder of the repository's pool, its state built, registered or not; or a node's
/// record held), its probability and whether it fails.
template<::tyr::ChanceEnvironment E, ::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::OutcomeNode<E, Kind>, C>
{
    urd::child<::tyr::planning::Node<Kind>, C> node;
    ygg::float_t probability;
    bool failed;
    ygg::float_t reward;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"node", &builder::node>,
                           urd::field<"probability", &builder::probability>,
                           urd::field<"failed", &builder::failed>,
                           urd::field<"reward", &builder::reward>> {};
    }
};
}

#endif
