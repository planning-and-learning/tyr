// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TEMPORAL_NETWORK_DATA_HPP_
#define TYR_PLANNING_STATES_TEMPORAL_NETWORK_DATA_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/temporal_network_row_data.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace urd
{

/// A simple temporal network in minimal form: timepoints t_0 (the origin, time 0), t_1, ... and, for each ordered pair, the
/// tightest bound d(i, j) on t_j - t_i that its constraints imply (::tyr::formalism::Bound: <= or <; infinity: unbounded). Kept
/// closed (all-pairs shortest paths, strictness carried along) under each new constraint, so that consistency, the
/// earliest and latest time of a timepoint, and the projection onto a subset of timepoints (exact for simple temporal
/// networks) are reads. Stored as one row per timepoint (the origin first), each an interned record that keeps only its
/// bounds into the anchors (TemporalNetworkRow): a timeline holds it in place (timeline_data.hpp); its builder closes it
/// (temporal_network_builder.hpp).
template<>
struct data<::tyr::planning::TemporalNetwork>
{
    /// Its timepoints' rows, by position.
    urd::Store<urd::sequence<urd::key<::tyr::planning::TemporalNetworkRow>>, urd::flat> rows;

    data() = default;

    explicit data(urd::Store<urd::sequence<urd::key<::tyr::planning::TemporalNetworkRow>>, urd::flat> rows_) : rows(std::move(rows_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"rows", &data::rows>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

}  // namespace urd

#endif
