// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/nodes/node_builder.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{
/// The builder of a plan (a builder only: stored nowhere): its start node (built, or a node's record held) and its
/// successors, each a built child (builders of the repository's pool, their states unpacked, registered or not, their
/// labels their own); and, of a temporal plan, its schedule (schedule_plan).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::Plan<::tyr::DeterministicTag, Kind>, C>
{
    urd::child<::tyr::planning::Node<Kind>, C> start_node;
    urd::Store<urd::sequence<urd::child<::tyr::planning::Successor<::tyr::DeterministicTag, Kind>, C>>> successors;
    urd::Store<urd::sequence<ygg::float_t>> times;
    urd::Store<urd::sequence<ygg::float_t>> durations;
    ygg::float_t schedule_metric {};

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"start_node", &builder::start_node>,
                           urd::field<"successors", &builder::successors>,
                           urd::field<"times", &builder::times>,
                           urd::field<"durations", &builder::durations>,
                           urd::field<"schedule_metric", &builder::schedule_metric>> {};
    }
};
}

#endif
