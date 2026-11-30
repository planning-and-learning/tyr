// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_builder.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_data.hpp"
#include "tyr/planning/nodes/node_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/index.hpp>

namespace urd
{
/// The builder of a plan (its index set where it is interned): its start node and its labeled nodes, each a child
/// (interned, or built: the functions that make plans make them built, builders of the repository's pool, their states
/// unpacked, registered or not, their labels interned); and, of a temporal plan, its schedule (schedule_plan: plan_data.hpp).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>, C>
{
    urd::key<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>> index;
    urd::built_t<urd::index<::tyr::planning::Node<Kind>>, C> start_node;
    urd::built_t<urd::flat_vector<urd::index<::tyr::planning::LabeledNode<Kind>>>, C> labeled_succ_nodes;
    urd::built_t<urd::flat_vector<ygg::float_t>, C> times;
    urd::built_t<urd::flat_vector<ygg::float_t>, C> durations;
    urd::built_t<ygg::float_t, C> schedule_metric = 0;
    urd::built_t<ygg::float_t, C> schedule_total_cost = 0;
    urd::built_t<bool, C> schedule_optimal = true;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"start_node", &builder::start_node>,
                           urd::field<"labeled_succ_nodes", &builder::labeled_succ_nodes>,
                           urd::field<"times", &builder::times>,
                           urd::field<"durations", &builder::durations>,
                           urd::field<"schedule_metric", &builder::schedule_metric>,
                           urd::field<"schedule_total_cost", &builder::schedule_total_cost>,
                           urd::field<"schedule_optimal", &builder::schedule_optimal>> {};
    }
};
}

#endif
