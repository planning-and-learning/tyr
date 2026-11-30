// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_DATA_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_data.hpp"
#include "tyr/planning/nodes/node_data.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{
/// A plan, packed: its start node and the labeled nodes that follow it, each stored in the state repository (their
/// indices), and, of a temporal plan, its schedule: each labeled node's happening's time, and each its duration (a
/// start's: its action's; NaN for the others); where the metric or total-cost of the node it ends in depends on durations
/// not fixed yet, their values at the schedule, and whether the schedule minimizes the metric (direction-normalized), as
/// the solver proved it (false: the plan's metric is that of a schedule meeting it, not proven optimal; true otherwise).
/// Stored there too, each once (its index).
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>>
{
    urd::key<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>> index;
    urd::index<::tyr::planning::Node<Kind>> start_node;
    urd::flat_vector<urd::index<::tyr::planning::LabeledNode<Kind>>> labeled_succ_nodes;
    urd::flat_vector<ygg::float_t> times;
    urd::flat_vector<ygg::float_t> durations;
    ygg::float_t schedule_metric = 0;
    ygg::float_t schedule_total_cost = 0;
    bool schedule_optimal = true;

    data() = default;

    data(urd::index<::tyr::planning::Node<Kind>> start_node_, urd::flat_vector<urd::index<::tyr::planning::LabeledNode<Kind>>> labeled_succ_nodes_) :
        index(),
        start_node(start_node_),
        labeled_succ_nodes(std::move(labeled_succ_nodes_)),
        times(),
        durations()
    {
    }

    data(urd::index<::tyr::planning::Node<Kind>> start_node_,
         urd::flat_vector<urd::index<::tyr::planning::LabeledNode<Kind>>> labeled_succ_nodes_,
         urd::flat_vector<ygg::float_t> times_,
         urd::flat_vector<ygg::float_t> durations_) :
        index(),
        start_node(start_node_),
        labeled_succ_nodes(std::move(labeled_succ_nodes_)),
        times(std::move(times_)),
        durations(std::move(durations_))
    {
    }

    data(urd::index<::tyr::planning::Node<Kind>> start_node_,
         urd::flat_vector<urd::index<::tyr::planning::LabeledNode<Kind>>> labeled_succ_nodes_,
         urd::flat_vector<ygg::float_t> times_,
         urd::flat_vector<ygg::float_t> durations_,
         ygg::float_t schedule_metric_,
         ygg::float_t schedule_total_cost_,
         bool schedule_optimal_) :
        index(),
        start_node(start_node_),
        labeled_succ_nodes(std::move(labeled_succ_nodes_)),
        times(std::move(times_)),
        durations(std::move(durations_)),
        schedule_metric(schedule_metric_),
        schedule_total_cost(schedule_total_cost_),
        schedule_optimal(schedule_optimal_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"start_node", &data::start_node>,
                           urd::field<"labeled_succ_nodes", &data::labeled_succ_nodes>,
                           urd::field<"times", &data::times>,
                           urd::field<"durations", &data::durations>,
                           urd::field<"schedule_metric", &data::schedule_metric>,
                           urd::field<"schedule_total_cost", &data::schedule_total_cost>,
                           urd::field<"schedule_optimal", &data::schedule_optimal>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>> key() const noexcept { return index; }
};
}

#endif
