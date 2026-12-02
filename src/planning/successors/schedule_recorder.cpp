// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/schedule_recorder.hpp"

#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"

#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <yggdrasil/core/config.hpp>

namespace planning = tyr::planning;

void planning::ScheduleRecorder::begin(const planning::TemporalNetworkBuilder& start)
{
    urd::clear_fields(*this);
    consistent = true;
    global.push_back(planning::Timepoint(0));
    include(start);
}

void planning::ScheduleRecorder::include(const planning::TemporalNetworkBuilder& step)
{
    while (global.size() < step.size())
        global.push_back(network.add_timepoint());
    if (!network.include(step, global))
        consistent = false;
}

void planning::ScheduleRecorder::record(const planning::TemporalNetworkBuilder& step)
{
    include(step);
    happenings.push_back(global.at(step.size() - 1));
}

void planning::ScheduleRecorder::end(planning::Timepoint start, planning::Timepoint end)
{ durations.push_back(planning::RecordedDuration { global.at(start.value), global.at(end.value) }); }

void planning::ScheduleRecorder::project(std::span<const planning::Timepoint> kept)
{
    // Each kept timepoint's global one, in their new order (not the old one's: from a copy).
    auto projected = urd::Store<urd::sequence<planning::Timepoint>>();
    for (const auto old : kept)
        projected.push_back(global.at(old.value));
    global.assign(projected.begin(), projected.end());
}

planning::ScheduleRecorder::Schedule planning::ScheduleRecorder::solve() const
{
    if (!consistent)
        throw std::invalid_argument("schedule: no schedule meets the plan's temporal constraints.");
    // Every timepoint's earliest time, checked against every bound; each happening's duration by its start's timepoint.
    auto times = urd::Store<urd::sequence<ygg::float_t>>();
    for (std::uint32_t t = 0; t < network.size(); ++t)
        times.push_back(network.earliest_time(planning::Timepoint(t)));
    if (!network.admits(times))
        throw std::invalid_argument("schedule: the schedule found violates a bound of the plan's temporal network.");
    auto by_start = urd::Store<urd::sequence<ygg::float_t>>(times.size(), std::numeric_limits<ygg::float_t>::quiet_NaN());
    for (const auto& duration : durations)
        by_start[duration.start.value] = times[duration.end.value] - times[duration.start.value];
    auto schedule = Schedule {};
    for (const auto happening : happenings)
    {
        schedule.times.push_back(times[happening.value]);
        schedule.durations.push_back(by_start[happening.value]);
    }
    return schedule;
}
