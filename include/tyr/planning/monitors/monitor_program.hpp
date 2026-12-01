// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_MONITORS_MONITOR_PROGRAM_HPP_
#define TYR_PLANNING_MONITORS_MONITOR_PROGRAM_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/monitors_builder.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/execution/declarations.hpp>

namespace tyr::planning
{

/// The formulas over the state trajectory of a task of kind Kind (its domain's and its own constraints, its goal's modal
/// parts and its goal preferences; a ground task's ground) as its monitors (formalism::monitor::compile_monitors), one per
/// top-level conjunct: its quantifier prefix (each binding a monitor of its own, tracked only where it left the monitor's
/// common formula: sparse, and never grounded; a ground monitor has none), the preference it is an occurrence of (soft)
/// or none (hard), and its formula, progressed state by state. A formula is a constraint record of
/// the task's repository, a progressed one inserted there when a state reaches it (formula progression with
/// simplification, no automaton made up front), so that a state's monitor entries resolve their formulas through it as
/// its other parts do: each operator progresses by its own rule (its record's anchor marks an instance of it: a window
/// anchored, a past operator's memory entry). A state formula is a conjunctive condition, the bindings for which it holds
/// a Datalog program's (StateFormulaProgram). Time is the step count in a task without durative actions (a window shifts by one per state) and the
/// temporal network's otherwise (a window's anchor a timepoint; a condition on it a case of the transition where the
/// network does not decide it). Not the task's: passed to what steps or reads the monitors, as an axiom evaluator is (an
/// environment, a search's workers, a goal strategy, a metric reading is-violated). A program and its workers
/// (make_worker) share the monitors; each has its own builder storage and workspace, which a step's buffers are drawn
/// from, and its callers take its lock.
template<TaskKind Kind>
class MonitorProgram
{
public:
    /// The program of `task`'s monitors, shared (an environment, a search and a goal strategy keep it alive, as an axiom
    /// evaluator), its state formula program run on `execution_context`.
    [[nodiscard]] static MonitorProgramPtr<Kind> create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context);
    ~MonitorProgram();

    /// A program for a worker: the same monitors, its own builder storage and workspace, run on `execution_context`.
    [[nodiscard]] MonitorProgramPtr<Kind> make_worker(ygg::ExecutionContextPtr execution_context) const;

    [[nodiscard]] const TaskPtr<Kind>& task() const noexcept;
    [[nodiscard]] const ygg::ExecutionContextPtr& execution_context() const noexcept;

    MonitorProgram(const MonitorProgram&) = delete;
    MonitorProgram& operator=(const MonitorProgram&) = delete;
    MonitorProgram(MonitorProgram&&) = delete;
    MonitorProgram& operator=(MonitorProgram&&) = delete;

    /// Whether there is nothing to monitor: no formula over the state trajectory and no precondition preference.
    [[nodiscard]] bool empty() const noexcept;

    /// Whether a transition steps the monitors (the task has formulas over the state trajectory).
    [[nodiscard]] bool has_monitors() const noexcept;

    /// Its monitors.
    [[nodiscard]] std::size_t size() const noexcept;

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
    TimelineBuilder* parts = nullptr;
    SymbolicCases* cases = nullptr;
};

/// Steps the monitors of `successor` (a copy of the parent's) through the parent's state (closed under the axioms): the
/// formulas left to hold from the successor on. False where a hard formula can no longer hold (a dead end: no successor),
/// or the case's conditions on time cannot be met.
template<TaskKind Kind>
bool step_monitors(const StateContext<Kind>& parent, MonitorsBuilder<Kind>& successor, const MonitorProgram<Kind>& program, MonitorTime time = {});

/// Counts into `successor` the violations of the precondition preferences of `action` (a durative action's at its end
/// where `end`) by its application with `binding` (its parameters' objects; none for a ground action, whose preferences
/// are ground under it) in `state`.
template<TaskKind Kind>
void count_preference_violations(const StateContext<Kind>& state,
                                 formalism::ActionVariantView<Kind> action,
                                 bool end,
                                 std::span<const urd::index<formalism::Object>> binding,
                                 MonitorsBuilder<Kind>& successor,
                                 const MonitorProgram<Kind>& program);

/// Whether no hard formula of the plan reaching `state` (closed under the axioms) is false whatever follows: false where
/// one ends false at the state and its progression through it is false, in every schedule of the state's time.
template<TaskKind Kind>
bool monitors_viable(const StateContext<Kind>& state, const MonitorProgram<Kind>& program);

/// Whether every hard formula holds if the plan ends in `state` (closed under the axioms), in some schedule of its time
/// (each case of the time conditions the temporal network does not decide tried): part of a goal.
template<TaskKind Kind>
bool monitors_accept(const StateContext<Kind>& state, const MonitorProgram<Kind>& program);

/// The violations of each of the task's preferences (by position) if the plan ends in `state`: its precondition
/// preferences' counts, its goal and constraint preferences' (each binding of a universal one) violated at the end, in
/// the schedule of its time with the fewest.
template<TaskKind Kind>
std::vector<ygg::float_t> preference_violations(const StateContext<Kind>& state, const MonitorProgram<Kind>& program);

}

#endif
