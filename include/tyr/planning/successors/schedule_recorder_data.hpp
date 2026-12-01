// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_DATA_HPP_
#define TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_DATA_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{
/// A plan's recording: the timeline over all its happenings (its network, durations, open actions' bounds and
/// constraints), each timepoint of the latest recorded state's frontier as a timepoint of it (`global`), and whether the
/// bounds recorded are consistent. Never interned: a builder of it is what a plan is recorded into
/// (schedule_recorder_builder.hpp).
template<>
struct data<::tyr::planning::ScheduleRecorder>
{
    urd::key<::tyr::planning::ScheduleRecorder> index;
    urd::key<::tyr::planning::Timeline> timeline;
    urd::flat_vector<::tyr::planning::Timepoint> global;
    bool consistent = true;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"timeline", &data::timeline>, urd::field<"global", &data::global>, urd::field<"consistent", &data::consistent>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::ScheduleRecorder> key() const noexcept { return index; }
};
}  // namespace urd

#endif
