// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SCHEDULE_PROGRAM_HPP_
#define TYR_PLANNING_SUCCESSORS_SCHEDULE_PROGRAM_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <cstdint>
#include <optional>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// What a schedule of a timeline must meet, as a solver decides it (none named here: a solver takes the program). A
/// schedule gives each of `timepoints` timepoints a time (the origin's 0) and each duration a value, such that:
/// - each difference bound holds: t_to - t_from <= bound (< where strict);
/// - an ended duration is its end's time minus its start's; an open one lies within its bounds, never below 0;
/// - each constraint over the expressions `nodes` (each node after its operands, a duration read by its position)
///   holds, and no divisor is 0 (PDDL leaves a division by zero undefined).
/// Made from a timeline (assign), its buffers kept, so that a worker's program allocates nothing once they have grown.
struct ScheduleProgram
{
    /// A bound on a difference of two timepoints' times: t_to - t_from <= bound (< where strict).
    struct Difference
    {
        Timepoint from;
        Timepoint to;
        formalism::Bound bound;
    };

    /// A duration: ended (`end` a timepoint: its value t_end - t_start), or open (`end` open_end: its value a variable
    /// within [min, max], each bound strict where it is).
    struct Duration
    {
        Timepoint start;
        Timepoint end;
        formalism::Bound min;
        formalism::Bound max;
    };

    std::uint32_t timepoints = 1;
    urd::Store<urd::sequence<Difference>> differences;
    urd::Store<urd::sequence<Duration>> durations;
    SymbolicNodes nodes;
    urd::Store<urd::sequence<SymbolicConstraint>> constraints;

    /// The program of a timeline: its network's finite bounds, its durations (an open one's bounds its open action's),
    /// its expression nodes and constraints.
    void assign(const TimelineBuilder& timeline);

    /// Whether every constraint and the node `objective` are linear in the durations: no product of two expressions that
    /// read durations, no division by one (what a solver optimizes exactly).
    [[nodiscard]] bool linear(SymbolicNodePosition objective) const;
};

/// A schedule a solver found: each timepoint's time (the origin's 0), each duration's value (by its position), and
/// whether it is optimal for the objective it was asked for (true without one).
struct ScheduleModel
{
    urd::Store<urd::sequence<ygg::float_t>> times;
    urd::Store<urd::sequence<ygg::float_t>> durations;
    bool optimal = true;
};

class Z3Solver;

/// Values of the symbolic values of `parts` (by position in parts.values) at one schedule meeting it: each duration
/// within its bounds where its constraints folded into them, the solver's model where constraints are left (`program`
/// the buffer it is made in). A state whose constraints decide every comparison over its values (an axiom's: Split)
/// gives every comparison its side at it. None where no schedule meets it.
[[nodiscard]] std::optional<urd::Store<urd::sequence<ygg::float_t>>> symbolic_witness(const TimelineBuilder& parts, Z3Solver& solver, ScheduleProgram& program);

}

#endif
