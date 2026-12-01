// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_BUILDER_HPP_
#define TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/schedule_recorder_data.hpp"

#include <optional>
#include <span>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/handle.hpp>
#include <urd/elements/index.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
class Z3Solver;
}

namespace urd
{
/// A plan being recorded (schedule_recorder_data.hpp): each step's timeline before the stepper projects it (its network,
/// durations, open actions' bounds and constraints) recorded into one timeline over all happenings (held in place, as a
/// state builder holds its timeline). Its schedule (solve) gives each happening a time.
template<typename C>
struct builder<::tyr::planning::ScheduleRecorder, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::key<::tyr::planning::ScheduleRecorder> index;
    urd::built_t<urd::key<::tyr::planning::Timeline>, C> timeline;
    urd::built_t<urd::flat_vector<::tyr::planning::Timepoint>, C> global;
    urd::built_t<bool, C> consistent;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    builder() { urd::clear_fields(*this); }

    /// Starts at a state whose timeline is `start`.
    void begin(const urd::builder<::tyr::planning::Timeline, C>& start);

    /// What `parts` requires (a step's, its new happening's timepoint the network's last; or the final state's with the
    /// goal's constraints): its network's bounds, its durations and their bounds, its constraints.
    void record(const urd::builder<::tyr::planning::Timeline, C>& parts);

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
        std::vector<ygg::float_t> times;
        std::vector<ygg::float_t> durations;
        std::vector<ygg::float_t> variables;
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
    ::tyr::planning::SymbolicNodePosition import_expression(const urd::builder<::tyr::planning::Timeline, C>& parts, ::tyr::planning::SymbolicNodePosition node);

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
    [[nodiscard]] std::vector<ygg::float_t> durations_by_start(std::span<const ygg::float_t> times) const;

    /// The recording's duration starting at the global timepoint `start` (added where it has none).
    ::tyr::planning::DurationPosition duration_of(::tyr::planning::Timepoint start);

    /// The expression at `node` of `parts` copied into the recording (`copied`: what is copied already, by node).
    ::tyr::planning::SymbolicNodePosition import_into(const urd::builder<::tyr::planning::Timeline, C>& parts, ::tyr::planning::SymbolicNodePosition node, std::vector<::tyr::planning::SymbolicNodePosition>& copied);

public:
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"timeline", &builder::timeline>, urd::field<"global", &builder::global>, urd::field<"consistent", &builder::consistent>> {};
    }
};
}  // namespace urd

#endif
