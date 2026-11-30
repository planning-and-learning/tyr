// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_MONITOR_PROGRAM_HPP_
#define TYR_PLANNING_SUCCESSORS_MONITOR_PROGRAM_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/monitor_parts.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

class SymbolicCases;
struct TemporalParts;

/// A task's formulas over the state trajectory (its domain's and its own constraints, its goal's modal parts and its
/// goal preferences) as monitors, one per top-level conjunct: its quantifier prefix (each binding a monitor of its own,
/// tracked only where it left the monitor's common formula: sparse, and never grounded), the preference it is an
/// occurrence of (soft) or none (hard), and its formula, progressed state by state. A formula is a node of the program's
/// pool, built when a state reaches it (formula progression with simplification, no automaton made up front): PDDL 3's
/// modal operators over state formulas take a fixed handful of formulas each; nested operators, past operators and
/// intervals (:trajectory-formulas) what progression reaches. A state formula is a derived atom (its axioms the task's).
/// Time is the step count in a task without durative actions (a window shifts by one per state) and the temporal
/// network's otherwise (a window's anchor a timepoint; a condition on it a case of the transition where the network does
/// not decide it). The task's program and its workers' (make_worker) share the monitors and the pool (behind a lock);
/// each program has its own builder storage, which the buffers of a step are drawn from, and its own caches, and its
/// callers take its lock (the task's own is read by whoever has no worker of its own: a metric, a node's violations).
class MonitorProgram
{
public:
    template<TaskKind Kind>
    explicit MonitorProgram(const Task<Kind>& task);
    ~MonitorProgram();

    /// A program for a worker: the same monitors and pool, its own builder storage and caches.
    [[nodiscard]] std::unique_ptr<MonitorProgram> make_worker() const;

    /// Its builder storage: what a step draws its buffers from (ygg::formalism::buffer), and its caller's too.
    [[nodiscard]] formalism::Builder& builders() const noexcept;

    MonitorProgram(const MonitorProgram&) = delete;
    MonitorProgram& operator=(const MonitorProgram&) = delete;
    MonitorProgram(MonitorProgram&&) = delete;
    MonitorProgram& operator=(MonitorProgram&&) = delete;

    /// Whether there is nothing to monitor: no formula over the state trajectory and no precondition preference.
    [[nodiscard]] bool empty() const noexcept;

    /// Whether a transition steps the monitors (the task has formulas over the state trajectory).
    [[nodiscard]] bool has_monitors() const noexcept;

    /// Whether time is the temporal network's (the task has durative actions or timed initial literals).
    [[nodiscard]] bool temporal() const noexcept;

    /// Its monitors.
    [[nodiscard]] std::size_t size() const noexcept;

    /// A monitor's formula before any state.
    [[nodiscard]] std::uint32_t initial(std::size_t monitor) const;

    /// Whether a monitor is a preference's occurrence (soft): its position among the task's preferences, or none (hard).
    [[nodiscard]] std::optional<std::uint32_t> preference(std::size_t monitor) const;

    /// A formula of its pool, written as a formula over the trajectory (?s<k> the k-th quantified variable, #k anchor k).
    [[nodiscard]] std::string formula(std::uint32_t formula) const;

    struct Impl;

    [[nodiscard]] Impl& impl() const noexcept { return *m_impl; }

private:
    explicit MonitorProgram(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> m_impl;
};

/// What stepping a successor's monitors writes in a temporal task: the successor's temporal part before its happening (a
/// condition on the time of the state stepped through constrains its network; the anchors of windows are roles of it),
/// and the case of the transition (where the network does not decide a condition: each side a case). None in a task
/// without durative actions.
struct MonitorTime
{
    TemporalParts* parts = nullptr;
    SymbolicCases* cases = nullptr;
};

/// Steps the monitors of `successor` (a copy of the parent's) through the parent's state (closed under the axioms): the
/// formulas left to hold from the successor on. False where a hard formula can no longer hold (a dead end: no successor),
/// or the case's conditions on time cannot be met.
template<TaskKind Kind>
bool step_monitors(const StateContext<Kind>& parent, MonitorParts& successor, const MonitorProgram& program, MonitorTime time = {});

/// Counts into `successor` the violations of `preferences` (an action's precondition preferences) by its application
/// with `objects` (its binding) in `state`.
template<TaskKind Kind>
void count_preference_violations(const StateContext<Kind>& state,
                                 formalism::ConstraintListView preferences,
                                 std::span<const std::uint32_t> objects,
                                 MonitorParts& successor,
                                 const MonitorProgram& program);

/// Whether no hard formula of the plan reaching `state` (closed under the axioms) is false whatever follows: false where
/// one ends false at the state and its progression through it is false, in every schedule of the state's time.
template<TaskKind Kind>
bool monitors_viable(const StateContext<Kind>& state, const MonitorProgram& program);

/// Whether every hard formula holds if the plan ends in `state` (closed under the axioms), in some schedule of its time
/// (each case of the time conditions the temporal network does not decide tried): part of a goal.
template<TaskKind Kind>
bool monitors_accept(const StateContext<Kind>& state, const MonitorProgram& program);

/// The violations of each of the task's preferences (by position) if the plan ends in `state`: its precondition
/// preferences' counts, its goal and constraint preferences' (each binding of a universal one) violated at the end, in
/// the schedule of its time with the fewest.
template<TaskKind Kind>
std::vector<ygg::float_t> preference_violations(const StateContext<Kind>& state, const MonitorProgram& program);

}

#endif
