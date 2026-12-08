// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_HPP_
#define TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"

#include <span>
#include <urd/elements/concepts.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
/// A durative action of a recorded plan that ended: the global timepoints of its start and of its end.
struct RecordedDuration
{
    Timepoint start;
    Timepoint end;
};

/// A plan being recorded: each step's temporal network before the stepper projects it, included into one network over
/// all happenings (`global`: each timepoint of the current step's network as a timepoint of it), each happening's
/// timepoint in it, in order, and the durations of the actions that ended. Its schedule is the network's earliest times.
/// Its state is its own: read and changed only through its operations.
class ScheduleRecorder
{
public:
    /// Starts at a state whose network is `start`, its origin at time `origin` (origin_time).
    void begin(const TemporalNetworkBuilderView& start, ygg::float_t origin);

    /// What a step's network requires, and its happening (the network's last timepoint).
    void record(const TemporalNetworkBuilderView& step);

    /// The action started at `start` ended at `end` (timepoints of the step's network last recorded).
    void end(Timepoint start, Timepoint end);

    /// The step's network after the stepper projected it: `kept` its timepoints kept, in their new order.
    void project(std::span<const Timepoint> kept);

    /// The plan's schedule: each happening's time, and its duration (a start's whose action ended; NaN for the others), in
    /// the order they were recorded, its network read through `symbols`. std::invalid_argument where none exists.
    struct Schedule
    {
        urd::Store<urd::sequence<ygg::float_t>> times;
        urd::Store<urd::sequence<ygg::float_t>> durations;
    };

    [[nodiscard]] Schedule solve(const StateSymbolRepository& symbols);

private:
    /// What a network requires, its origin at time `origin`, its timepoints mapped to the recording's (added where they
    /// are new).
    void include(const TemporalNetworkBuilderView& step, ygg::float_t origin);

    /// Its network's rows: declared first, so that they outlive the network that holds them.
    urd::Store<urd::slots<TemporalNetworkRowBuilder>> m_rows;
    TemporalNetworkBuilder m_network;
    urd::Store<urd::sequence<Timepoint>> m_global;
    urd::Store<urd::sequence<Timepoint>> m_happenings;
    urd::Store<urd::sequence<RecordedDuration>> m_durations;
    bool m_consistent = true;

    /// Scratch, kept with the recorder (a pooled one keeps its capacity): the kept timepoints' global ones while they are
    /// projected; every timepoint's earliest time, and each start's duration, while the schedule is solved.
    urd::Store<urd::sequence<Timepoint>> m_projected;
    urd::Store<urd::sequence<ygg::float_t>> m_times;
    urd::Store<urd::sequence<ygg::float_t>> m_by_start;

public:
    /// What emptying a drawn recorder clears (urd::clear_fields).
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"network", &ScheduleRecorder::m_network>,
                           urd::field<"global", &ScheduleRecorder::m_global>,
                           urd::field<"happenings", &ScheduleRecorder::m_happenings>,
                           urd::field<"durations", &ScheduleRecorder::m_durations>,
                           urd::field<"consistent", &ScheduleRecorder::m_consistent>> {};
    }
};
}  // namespace tyr::planning

#endif
