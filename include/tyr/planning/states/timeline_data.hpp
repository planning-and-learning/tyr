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
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace urd
{

/// A state's timeline as its state symbol repository stores it: its open durative actions, its frontier (the
/// timepoints a new happening is ordered after), the range [next_timed_literal, due_timed_literals_end) of timed
/// initial literals still required by the elapsed time, the
/// temporal network over the frontier (the origin, then the open actions' starts: the anchors; of its bounds only
/// those into an anchor, the only ones a future happening reads; its origin at its origin_time, so that a state
/// holds no time a node holds), and the timed effects its open actions enabled with their objects. Canonical once
/// the stepper ordered it: two states with equal facts and numeric values are the same state iff their timelines
/// are. A classical state's holds nothing (its network the origin alone).
template<>
struct data<::tyr::planning::Timeline>
{
    urd::key<::tyr::planning::Timeline> index;
    urd::Store<urd::sequence<::tyr::planning::OpenAction>, urd::flat> open;
    urd::data<::tyr::planning::Frontier> frontier;
    ::tyr::planning::TimedLiteralPosition next_timed_literal;
    urd::data<::tyr::planning::TemporalNetwork> network;
    urd::Store<urd::sequence<::tyr::planning::EnabledEffect>, urd::flat> enabled;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> enabled_objects;
    ::tyr::planning::TimedLiteralPosition due_timed_literals_end;

    data() = default;

    explicit data(urd::Store<urd::sequence<::tyr::planning::OpenAction>, urd::flat> open_,
                  urd::data<::tyr::planning::Frontier> frontier_,
                  ::tyr::planning::TimedLiteralPosition next_timed_literal_,
                  urd::data<::tyr::planning::TemporalNetwork> network_,
                  urd::Store<urd::sequence<::tyr::planning::EnabledEffect>, urd::flat> enabled_,
                  urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> enabled_objects_,
                  ::tyr::planning::TimedLiteralPosition due_timed_literals_end_) :
        index(),
        open(std::move(open_)),
        frontier(std::move(frontier_)),
        next_timed_literal(next_timed_literal_),
        network(std::move(network_)),
        enabled(std::move(enabled_)),
        enabled_objects(std::move(enabled_objects_)),
        due_timed_literals_end(due_timed_literals_end_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &data::open>,
                           urd::field<"frontier", &data::frontier>,
                           urd::field<"next_timed_literal", &data::next_timed_literal>,
                           urd::field<"network", &data::network>,
                           urd::field<"enabled", &data::enabled>,
                           urd::field<"enabled_objects", &data::enabled_objects>,
                           urd::field<"due_timed_literals_end", &data::due_timed_literals_end>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Timeline> key() const noexcept { return index; }
};

}  // namespace urd

#endif
