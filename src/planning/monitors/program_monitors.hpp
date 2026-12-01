// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_MONITORS_PROGRAM_MONITORS_HPP_
#define TYR_SRC_PLANNING_MONITORS_PROGRAM_MONITORS_HPP_

#include "time_cases.hpp"

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <variant>
#include <vector>

// What a program reads of a task's monitors (formalism::monitor::compile_monitors): their formulas' anchors and the
// rules of the state formula program over their state formulas (their candidates). Private to monitor_program.cpp (one translation unit, its anonymous namespace).

namespace tyr::planning
{

namespace
{

/// Whether the formula ends holding.
template<TaskKind Kind>
Truth ends_holding(Step<Kind>& step, const Term<Kind>& term)
{ return step.ends(term) ? Truth::TRUE : Truth::FALSE; }

/// Appends the anchors of a formula as written to `out` (in the order Step reads them): with durative actions a window
/// of a future operator not below another operator over time is read from the origin (1), each other is a template (0).
template<TaskKind Kind>
void initial_anchors(const f::ConstraintView<Kind>& view, bool temporal, bool nested, Anchors& out)
{
    std::visit(
        [&]<typename R>(const urd::index_view<R, f::Repository>& record)
        {
            if constexpr (FutureTimedRecord<R>)
                out.push_back(temporal && !nested && !window_of(record, written_anchor).untimed() ? instance_anchor : written_anchor);
            else if constexpr (AnchoredRecord<R>)
                out.push_back(written_anchor);
            urd::for_each_child<f::ConstraintTypes<Kind>, R>(record,
                                                         [&](const auto& child) { initial_anchors<Kind>(child, temporal, nested || !ConnectiveRecord<R>, out); });
        },
        view);
}

/// A monitor as the program steps it: its record, its formula with its initial anchors (its candidates: assign_candidates).
template<TaskKind Kind>
Monitor<Kind> program_monitor(const Shared<Kind>& shared, f::MonitorView<Kind> record)
{
    const auto formula = record.formula();
    const auto universal = record.universal();
    auto monitor = Monitor<Kind> { record, Step<Kind>::formula_of(formula), {}, {}, std::vector<std::uint8_t>(universal.begin(), universal.end()) };
    initial_anchors<Kind>(formula, shared.temporal, false, monitor.anchors);
    return monitor;
}

/// Gives each monitor of `monitors` the rules of the state formula program over its state formulas: its candidates.
template<TaskKind Kind>
void assign_candidates(const StateFormulaProgram& program, std::vector<Monitor<Kind>>& monitors)
{
    for (auto& monitor : monitors)
        for (const auto& [predicate, candidate] : program.candidates())
            if (candidate.monitor == monitor.record.index())
                monitor.candidates.push_back(Candidate { predicate, candidate.positions });
}
}

}

#endif
