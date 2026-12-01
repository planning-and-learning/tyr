// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_HPP_
#define TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_HPP_

#include "tyr/planning/states/timeline_builder.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <urd/elements/concepts.hpp>
#include <urd/elements/handle.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

class Z3Solver;

/// What the happenings of a temporal plan require of their times, recorded while it is replayed (each step's
/// temporal part before the stepper projects it: its network, durations, open actions' bounds and constraints), as one
/// temporal part over all happenings: the origin 0, then each happening after the plan's start in turn (and the
/// timepoints of the start state's frontier). Its schedule (solve) gives each happening a time.
class ScheduleRecorder
{
public:
    /// Starts at a state whose temporal part is `parts`.
    void begin(const TimelineBuilder& parts);

    /// What `parts` requires (a step's, its new happening's timepoint the network's last; or the final state's with the
    /// goal's constraints): its network's bounds, its durations and their bounds, its constraints.
    void record(const TimelineBuilder& parts);

    /// The frontier after the stepper projected it: `kept` its timepoints kept, in their new order.
    void project(std::span<const Timepoint> kept);

    /// The plan's schedule: each happening's time (index: its timepoint, the start's frontier first), each duration's
    /// value by its start's timepoint (NaN where its action did not end), and each duration variable's value (by its
    /// position among the recorded durations). From the network's earliest times where no constraint over durations is
    /// left and nothing is optimized, the solver's model otherwise; with an objective (an expression of import_expression),
    /// one minimizing it where the solver decides that exactly (`optimal`: linear constraints and objective, its optimum
    /// attained), any schedule meeting the plan otherwise. std::invalid_argument where none exists.
    struct Schedule
    {
        std::vector<ygg::float_t> times;
        std::vector<ygg::float_t> durations;
        std::vector<ygg::float_t> variables;
        bool optimal = true;
    };

    /// What a schedule minimizes: the expression at `node` (import_expression's), negated where `minimize` is false.
    struct Objective
    {
        SymbolicNodePosition node;
        bool minimize = true;
    };

    [[nodiscard]] Schedule solve(Z3Solver& solver, std::optional<Objective> objective = std::nullopt) const;

    /// The expression at `node` of `parts` (a recorded step's or the final state's temporal part, its durations named by
    /// their frontier's timepoints as recorded last), as a node of the recording.
    SymbolicNodePosition import_expression(const TimelineBuilder& parts, SymbolicNodePosition node);

    /// A number, as a node of the recording.
    SymbolicNodePosition constant(ygg::float_t value);

    /// The value of a node of the recording at `schedule`.
    [[nodiscard]] ygg::float_t value_at(const Schedule& schedule, SymbolicNodePosition node) const;

    /// The global timepoint of the frontier's timepoint `local` (its happening).
    [[nodiscard]] Timepoint global(Timepoint local) const { return m_global.at(local.value); }

private:
    /// The network's earliest times, an open duration its lower bound (where nothing needs the solver).
    [[nodiscard]] Schedule earliest_schedule() const;

    /// The solver's schedule, one minimizing `objective` where it has one.
    [[nodiscard]] Schedule solved_schedule(Z3Solver& solver, std::optional<Objective> objective) const;

    /// Each happening's duration by its start's timepoint (NaN where none starts there or its action did not end).
    [[nodiscard]] std::vector<ygg::float_t> durations_by_start(std::span<const ygg::float_t> times) const;

    DurationPosition duration_of(Timepoint start);

    /// The expression at `node` of `parts` copied into the recording (`copied`: what is copied already, by node).
    SymbolicNodePosition import_into(const TimelineBuilder& parts, SymbolicNodePosition node, std::vector<SymbolicNodePosition>& copied);

    TimelineBuilder m_parts;
    std::vector<Timepoint> m_global;
    bool m_consistent = true;

public:
    /// Its recording, which begin() empties (urd::clear_fields: the buffers' capacity kept).
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"parts", &ScheduleRecorder::m_parts>,
                           urd::field<"global", &ScheduleRecorder::m_global>,
                           urd::field<"consistent", &ScheduleRecorder::m_consistent>> {};
    }
};

}

#endif
