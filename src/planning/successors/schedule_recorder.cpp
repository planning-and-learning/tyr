// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/schedule_recorder.hpp"

#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/temporal_network_view.hpp"

#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>

namespace planning = tyr::planning;

void planning::ScheduleRecorder::begin(const planning::TemporalNetworkBuilderView& start, ygg::float_t origin)
{
    urd::clear_fields(*this);
    clear(m_network, m_rows);
    m_consistent = true;
    m_global.push_back(planning::Timepoint(0));
    include(start, origin);
}

void planning::ScheduleRecorder::include(const planning::TemporalNetworkBuilderView& step, ygg::float_t origin)
{
    while (m_global.size() < step.timepoints())
        m_global.push_back(add_timepoint(m_network, m_rows));
    if (!planning::include(m_network, step, m_global, origin))
        m_consistent = false;
}

void planning::ScheduleRecorder::record(const planning::TemporalNetworkBuilderView& step)
{
    include(step, 0);
    m_happenings.push_back(m_global.at(step.timepoints() - 1));
}

void planning::ScheduleRecorder::end(planning::Timepoint start, planning::Timepoint end)
{ m_durations.push_back(planning::RecordedDuration { m_global.at(start.value), m_global.at(end.value) }); }

void planning::ScheduleRecorder::project(std::span<const planning::Timepoint> kept)
{
    // Each kept timepoint's global one, in their new order (not the old one's: from a copy).
    m_projected.clear();
    for (const auto old : kept)
        m_projected.push_back(m_global.at(old.value));
    m_global.assign(m_projected.begin(), m_projected.end());
}

planning::ScheduleRecorder::Schedule planning::ScheduleRecorder::solve(const planning::StateSymbolRepository& symbols)
{
    if (!m_consistent)
        throw std::invalid_argument("schedule: no schedule meets the plan's temporal constraints.");
    // Every timepoint's earliest time, checked against every bound; each happening's duration by its start's timepoint.
    const auto read = planning::TemporalNetworkBuilderView(&m_network, &symbols);
    auto& times = m_times;
    times.clear();
    for (std::uint32_t t = 0; t < read.timepoints(); ++t)
        times.push_back(read.earliest_time(planning::Timepoint(t)));
    if (!read.admits(times))
        throw std::invalid_argument("schedule: the schedule found violates a bound of the plan's temporal network.");
    auto& by_start = m_by_start;
    by_start.assign(times.size(), std::numeric_limits<ygg::float_t>::quiet_NaN());
    for (const auto& duration : m_durations)
        by_start[duration.start.value] = times[duration.end.value] - times[duration.start.value];
    auto schedule = Schedule {};
    for (const auto happening : m_happenings)
    {
        schedule.times.push_back(times[happening.value]);
        schedule.durations.push_back(by_start[happening.value]);
    }
    return schedule;
}
