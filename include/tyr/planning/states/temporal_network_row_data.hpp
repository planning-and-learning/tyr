// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TEMPORAL_NETWORK_ROW_DATA_HPP_
#define TYR_PLANNING_STATES_TEMPORAL_NETWORK_ROW_DATA_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace urd
{

/// A row of a temporal network as its state symbol repository stores it: the tightest bound d(i, t) on t - t_i from its
/// timepoint t_i to each timepoint t by position, only those into the network's anchors (its first timepoints: the
/// origin and the open actions' starts); the others are implied (TemporalNetwork::distance). Interned: the networks of
/// many states share their equal rows.
template<>
struct data<::tyr::planning::TemporalNetworkRow>
{
    urd::key<::tyr::planning::TemporalNetworkRow> index;
    urd::Store<urd::sequence<::tyr::formalism::Bound>, urd::flat> bounds;

    data() = default;

    explicit data(urd::Store<urd::sequence<::tyr::formalism::Bound>, urd::flat> bounds_) : index(), bounds(std::move(bounds_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"bounds", &data::bounds>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::TemporalNetworkRow> key() const noexcept { return index; }
};

}  // namespace urd

#endif
