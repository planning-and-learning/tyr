// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_FRONTIER_DATA_HPP_
#define TYR_PLANNING_STATES_FRONTIER_DATA_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <cstdint>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>

namespace urd
{

/// The frontier of a state's timeline: the timepoints a new happening is ordered after, by what it reads and writes. Each
/// state variable's last writer, the readers since, the open actions' starts that protect what they read over all; in a
/// task with formulas over the state trajectory (PDDL 3) the latest happening (the states follow in time) and the anchors
/// of the monitors' windows. A timeline holds it in place (timeline_data.hpp); its builder orders and records happenings (frontier_builder.hpp).
template<>
struct data<::tyr::planning::Frontier>
{
    urd::flat_vector<::tyr::planning::FrontierEntry> writers;
    urd::flat_vector<::tyr::planning::FrontierEntry> readers;
    urd::flat_vector<::tyr::planning::FrontierEntry> over_all;
    urd::flat_vector<::tyr::planning::FrontierEntry> numeric_writers;
    urd::flat_vector<::tyr::planning::FrontierEntry> numeric_readers;
    urd::flat_vector<::tyr::planning::FrontierEntry> anchors;
    /// The latest happening, where the states follow in time; the origin otherwise.
    ::tyr::planning::Timepoint latest;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"writers", &data::writers>,
                           urd::field<"readers", &data::readers>,
                           urd::field<"over_all", &data::over_all>,
                           urd::field<"numeric_writers", &data::numeric_writers>,
                           urd::field<"numeric_readers", &data::numeric_readers>,
                           urd::field<"anchors", &data::anchors>,
                           urd::field<"latest", &data::latest>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

}  // namespace urd

#endif
