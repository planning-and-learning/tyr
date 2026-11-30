// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_NODE_BUILDER_HPP_
#define TYR_PLANNING_NODES_NODE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_data.hpp"
#include "tyr/planning/states/state_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// The builder of a search node (its index set where it is interned): its state a child (urd::child: interned, its key;
/// built, its builder held by its handle, registered or not; or a record of its own; none until one is given), its
/// metric, its accumulators, and whether its metric is a number (node_data.hpp). The functions that make nodes make them with their states built (state
/// builders of their repository's pool).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::Node<Kind>, C>
{
    urd::key<::tyr::planning::Node<Kind>> index;
    urd::built_t<urd::key<::tyr::planning::State<Kind>>, C> state;
    urd::built_t<ygg::float_t, C> metric;
    urd::built_t<ygg::float_t, C> total_cost;
    urd::built_t<ygg::float_t, C> total_time;
    urd::built_t<bool, C> metric_fixed = true;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"state", &builder::state>,
                           urd::field<"metric", &builder::metric>,
                           urd::field<"total_cost", &builder::total_cost>,
                           urd::field<"total_time", &builder::total_time>,
                           urd::field<"metric_fixed", &builder::metric_fixed>> {};
    }
};
}

#endif
