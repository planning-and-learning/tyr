// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_DATA_HPP_
#define TYR_PLANNING_STATES_TIMELINE_DATA_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_data.hpp"
#include "tyr/planning/states/frontier_view.hpp"
#include "tyr/planning/states/temporal_network_data.hpp"
#include "tyr/planning/states/temporal_network_view.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <cstdint>
#include <utility>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// A state's timeline as its state symbol repository stores it: its open durative actions, its frontier (the timepoints
/// a new happening is ordered after), the next timed initial literal to happen (how many have), the minimal temporal network over
/// the frontier (the origin first), the durations it still reads, the values and constraints over them (a pool of
/// expression nodes, each after its operands), the part of total-cost that depends on them (pending_total_cost: what
/// increments over durations not fixed yet added; its node's accumulator holds the rest), and the timed effects its open
/// actions enabled with their objects. Canonical once the stepper ordered it: two states with equal facts and numeric
/// values are the same state iff their timelines are. A classical state's is empty (its repository's empty_timeline()).
template<>
struct data<::tyr::planning::Timeline>
{
    urd::key<::tyr::planning::Timeline> index;
    urd::flat_vector<::tyr::planning::OpenAction> open;
    urd::data<::tyr::planning::Frontier> frontier;
    ::tyr::planning::TimedLiteralPosition next_timed_literal;
    urd::data<::tyr::planning::TemporalNetwork> network;
    urd::flat_vector<::tyr::planning::DurationVariable> durations;
    urd::flat_vector<::tyr::planning::FlatSymbolicNode> nodes;
    urd::flat_vector<::tyr::planning::SymbolicValue> values;
    urd::flat_vector<::tyr::planning::SymbolicConstraint> constraints;
    urd::flat_optional<::tyr::planning::SymbolicNodePosition> pending_total_cost;
    urd::flat_vector<::tyr::planning::EnabledEffect> enabled;
    urd::flat_vector<urd::index<::tyr::formalism::Object>> enabled_objects;

    data() = default;

    explicit data(urd::flat_vector<::tyr::planning::OpenAction> open_,
                  urd::data<::tyr::planning::Frontier> frontier_,
                  ::tyr::planning::TimedLiteralPosition next_timed_literal_,
                  urd::data<::tyr::planning::TemporalNetwork> network_,
                  urd::flat_vector<::tyr::planning::DurationVariable> durations_,
                  urd::flat_vector<::tyr::planning::FlatSymbolicNode> nodes_,
                  urd::flat_vector<::tyr::planning::SymbolicValue> values_,
                  urd::flat_vector<::tyr::planning::SymbolicConstraint> constraints_,
                  urd::flat_optional<::tyr::planning::SymbolicNodePosition> pending_total_cost_,
                  urd::flat_vector<::tyr::planning::EnabledEffect> enabled_,
                  urd::flat_vector<urd::index<::tyr::formalism::Object>> enabled_objects_) :
        index(),
        open(std::move(open_)),
        frontier(std::move(frontier_)),
        next_timed_literal(std::move(next_timed_literal_)),
        network(std::move(network_)),
        durations(std::move(durations_)),
        nodes(std::move(nodes_)),
        values(std::move(values_)),
        constraints(std::move(constraints_)),
        pending_total_cost(std::move(pending_total_cost_)),
        enabled(std::move(enabled_)),
        enabled_objects(std::move(enabled_objects_))
    {
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &data::open>,
                           urd::field<"frontier", &data::frontier>,
                           urd::field<"next_timed_literal", &data::next_timed_literal>,
                           urd::field<"network", &data::network>,
                           urd::field<"durations", &data::durations>,
                           urd::field<"nodes", &data::nodes>,
                           urd::field<"values", &data::values>,
                           urd::field<"constraints", &data::constraints>,
                           urd::field<"pending_total_cost", &data::pending_total_cost>,
                           urd::field<"enabled", &data::enabled>,
                           urd::field<"enabled_objects", &data::enabled_objects>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Timeline> key() const noexcept { return index; }
};

}  // namespace urd

#endif
