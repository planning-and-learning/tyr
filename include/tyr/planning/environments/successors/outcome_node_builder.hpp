// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/successors/outcome_node_data.hpp"
#include "tyr/planning/nodes/node_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// The builder of an outcome listed with its probability: its node, a child (interned, or built: generating a successor makes it a
/// builder of the repository's pool, its state built, registered or not), its probability and whether it fails.
template<::tyr::planning::ChanceEnvironment E, ::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::OutcomeNode<E, Kind>, C>
{
    urd::key<::tyr::planning::OutcomeNode<E, Kind>> index;
    urd::built_t<urd::index<::tyr::planning::Node<Kind>>, C> node;
    urd::built_t<ygg::float_t, C> probability;
    urd::built_t<bool, C> failed;
    urd::built_t<ygg::float_t, C> reward;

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
