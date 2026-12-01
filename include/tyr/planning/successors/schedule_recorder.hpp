// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_HPP_
#define TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_builder.hpp"

#include <optional>
#include <span>
#include <urd/elements/handle.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
class Z3Solver;

/// A plan being recorded: each step's timeline before the stepper projects it (its network,
/// durations, open actions' bounds and constraints) recorded into one timeline over all happenings (held in place, as a
/// state builder holds its timeline). Its schedule (solve) gives each happening a time.
struct ScheduleRecorder
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): what it works on, read by its users.
    TimelineBuilder timeline;
    urd::Store<urd::sequence<Timepoint>> global;
    bool consistent = true;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// Starts at a state whose timeline is `start`.
    void begin(const ::tyr::planning::TimelineBuilder& start);

    /// What `parts` requires (a step's, its new happening's timepoint the network's last; or the final state's with the
    /// goal's constraints): its network's bounds, its durations and their bounds, its constraints.
    void record(const ::tyr::planning::TimelineBuilder& parts);

    /// The frontier after the stepper projected it: `kept` its timepoints kept, in their new order.
    void project(std::span<const ::tyr::planning::Timepoint> kept);

    /// The plan's schedule: each happening's time (index: its timepoint, the start's frontier first), each duration's
    /// value by its start's timepoint (NaN where its action did not end), and each duration variable's value (by its
    /// position among the recorded durations). From the network's earliest times where no constraint over durations is
    /// left and nothing is optimized, the solver's model otherwise; with an objective (an expression of
    /// import_expression), one minimizing it where the solver decides that exactly (`optimal`: linear constraints and
    /// objective, its optimum attained), any schedule meeting the plan otherwise. std::invalid_argument where none exists.
    struct Schedule
    {
        urd::Store<urd::sequence<ygg::float_t>> times;
        urd::Store<urd::sequence<ygg::float_t>> durations;
        urd::Store<urd::sequence<ygg::float_t>> variables;
        bool optimal = true;
    };

    /// What a schedule minimizes: the expression at `node` (import_expression's), negated where `minimize` is false.
    struct Objective
    {
        ::tyr::planning::SymbolicNodePosition node;
        bool minimize = true;
    };

    [[nodiscard]] Schedule solve(::tyr::planning::Z3Solver& solver, std::optional<Objective> objective = std::nullopt) const;

    /// The expression at `node` of `parts` (a recorded step's or the final state's timeline, its durations named by their
    /// frontier's timepoints as recorded last), as a node of the recording.
    ::tyr::planning::SymbolicNodePosition import_expression(const ::tyr::planning::TimelineBuilder& parts, ::tyr::planning::SymbolicNodePosition node);

    /// A number, as a node of the recording.
    ::tyr::planning::SymbolicNodePosition constant(ygg::float_t value);

    /// The value of a node of the recording at `schedule`.
    [[nodiscard]] ygg::float_t value_at(const Schedule& schedule, ::tyr::planning::SymbolicNodePosition node) const;

private:
    /// The network's earliest times, an open duration its lower bound (where nothing needs the solver).
    [[nodiscard]] Schedule earliest_schedule() const;

    /// The solver's schedule, one minimizing `objective` where it has one.
    [[nodiscard]] Schedule solved_schedule(::tyr::planning::Z3Solver& solver, std::optional<Objective> objective) const;

    /// Each happening's duration by its start's timepoint (NaN where none starts there or its action did not end).
    [[nodiscard]] urd::Store<urd::sequence<ygg::float_t>> durations_by_start(std::span<const ygg::float_t> times) const;

    /// The recording's duration starting at the global timepoint `start` (added where it has none).
    ::tyr::planning::DurationPosition duration_of(::tyr::planning::Timepoint start);

    /// The expression at `node` of `parts` copied into the recording (`copied`: what is copied already, by node).
    ::tyr::planning::SymbolicNodePosition import_into(const ::tyr::planning::TimelineBuilder& parts, ::tyr::planning::SymbolicNodePosition node, urd::Store<urd::sequence<::tyr::planning::SymbolicNodePosition>>& copied);

public:
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"timeline", &ScheduleRecorder::timeline>, urd::field<"global", &ScheduleRecorder::global>, urd::field<"consistent", &ScheduleRecorder::consistent>> {};
    }
};
}  // namespace tyr::planning

#endif
