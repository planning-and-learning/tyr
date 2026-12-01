// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_MONITORS_PROGRAM_MONITORS_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_MONITORS_PROGRAM_MONITORS_HPP_

#include "time_cases.hpp"

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <variant>
#include <vector>

// What a program reads of a task's monitors (formalism::monitor::compile_monitors): their formulas' anchors and the
// candidates of their state formulas. Private to monitor_program.cpp (one translation unit, its anonymous namespace).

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

/// Appends to `out` the candidates of the state formulas of a lifted monitor's formula (`width` the slots of its prefix),
/// each once; a ground monitor has none (it has no prefix).
template<TaskKind Kind>
void collect_candidates(const f::ConstraintView<Kind>& view, std::size_t width, std::vector<Candidate>& out)
{
    std::visit(
        [&]<typename R>(const urd::index_view<R, f::Repository>& record)
        {
            if constexpr (std::same_as<R, f::StateConstraint<LiftedTag>>)
            {
                auto candidate = Candidate { static_cast<std::uint32_t>(record.atom().predicate().index().value), {} };
                for (const auto term : record.atom().terms())
                {
                    const auto* parameter = std::get_if<f::ParameterPosition>(&term);
                    candidate.slots.push_back(parameter != nullptr && parameter->value < width ? parameter->value : no_slot);
                }
                if (std::ranges::find(out, candidate) == out.end())
                    out.push_back(std::move(candidate));
            }
            urd::for_each_child<f::ConstraintTypes<Kind>, R>(record, [&](const auto& child) { collect_candidates<Kind>(child, width, out); });
        },
        view);
}

/// A monitor as the program steps it: its record, its formula with its initial anchors, its candidates.
template<TaskKind Kind>
Monitor<Kind> program_monitor(const Shared<Kind>& shared, f::MonitorView<Kind> record)
{
    const auto formula = record.formula();
    auto monitor = Monitor<Kind> { record, Step<Kind>::formula_of(formula), {}, {} };
    initial_anchors<Kind>(formula, shared.temporal, false, monitor.anchors);
    if (monitor.width() > 0)
        collect_candidates<Kind>(formula, monitor.width(), monitor.candidates);
    return monitor;
}

}

}

#endif
