// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_MONITORS_COMPILE_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_MONITORS_COMPILE_HPP_

#include "time_cases.hpp"

#include <array>
#include <cstddef>
#include <vector>

// Compiling a task's formulas into monitors: their conjuncts, quantifier prefixes, preferences and anchors.
// Private to monitor_program.cpp (one translation unit, its anonymous namespace).

namespace tyr::planning
{

namespace
{

/// Whether the formula ends holding.
Truth ends_holding(Step& step, const Term& term) { return step.ends(term) ? Truth::TRUE : Truth::FALSE; }

/// Appends the anchors of a formula as written to `out` (in the order Step reads them): with durative actions a window
/// of a future operator not below another operator over time is read from the origin (1), each other is a template (0).
void initial_anchors(const f::ConstraintView& view, bool temporal, bool nested, Anchors& out)
{
    std::visit(
        [&]<typename R>(const urd::index_view<R, f::Repository>& record)
        {
            if constexpr (FutureTimedRecord<R>)
                out.push_back(temporal && !nested && !window_of(record, written_anchor).untimed() ? instance_anchor : written_anchor);
            else if constexpr (AnchoredRecord<R>)
                out.push_back(written_anchor);
            urd::for_each_child<f::ConstraintTypes, R>(record,
                                                       [&](const auto& child) { initial_anchors(child, temporal, nested || !ConnectiveRecord<R>, out); });
        },
        view);
}

/// Removes the slots of a monitor's quantifier prefix that none of its state formulas reads: such a slot does not change
/// its value (over a nonempty domain a forall or an exists of equal values is that value), so its bindings are neither
/// tracked nor expanded. Its formula's later slots move down (Step::substitute: the removed one is read nowhere, so the
/// object put in its place appears nowhere); a removed slot of its preference makes each violation count once per object.
void drop_unread_slots(const Shared& shared, Step& step, Monitor& monitor)
{
    if (shared.objects.empty())
        return;
    auto read = std::vector<bool>(monitor.forall.size(), false);
    for (const auto& candidate : monitor.candidates)
        for (const auto slot : candidate.slots)
            if (slot != no_slot)
                read[slot] = true;
    const auto placeholder = std::array { shared.objects.front() };
    for (auto slot = monitor.forall.size(); slot-- > 0;)
    {
        if (read[slot])
            continue;
        monitor.initial = step.substitute(step.view(monitor.initial), static_cast<std::uint32_t>(slot), placeholder);
        monitor.forall.erase(monitor.forall.begin() + static_cast<std::ptrdiff_t>(slot));
        if (slot < monitor.depth)
        {
            monitor.multiplicity *= shared.objects.size();
            --monitor.depth;
        }
        for (auto& candidate : monitor.candidates)
            for (auto& candidate_slot : candidate.slots)
                if (candidate_slot != no_slot && candidate_slot > slot)
                    --candidate_slot;
    }
}

/// Appends the monitors of a formula over the state trajectory to `out`: its conjuncts each (under universal quantifiers
/// only), its leading quantifiers its prefix, its leading preference its occurrence; each with the candidates of its
/// state formulas.
void add_monitors(const Shared& shared,
                  Step& step,
                  f::ConstraintView constraint,
                  std::vector<bool> forall,
                  std::optional<std::uint32_t> preference,
                  std::uint32_t depth,
                  std::vector<Monitor>& out)
{
    const auto all_universal = std::ranges::all_of(forall, [](bool universal) { return universal; });
    if (const auto* conjunction = std::get_if<f::MultiConstraintView<f::AndTag>>(&constraint);
        conjunction != nullptr && !preference.has_value() && all_universal)
    {
        for (const auto operand : conjunction->operands())
            add_monitors(shared, step, operand, forall, preference, depth, out);
        return;
    }
    if (const auto* universal = std::get_if<f::QuantifiedConstraintView<f::ForallTag>>(&constraint))
    {
        forall.insert(forall.end(), universal->variables().size(), true);
        add_monitors(shared, step, universal->operand(), std::move(forall), preference, depth, out);
        return;
    }
    if (const auto* existential = std::get_if<f::QuantifiedConstraintView<f::ExistsTag>>(&constraint))
    {
        forall.insert(forall.end(), existential->variables().size(), false);
        add_monitors(shared, step, existential->operand(), std::move(forall), preference, depth, out);
        return;
    }
    if (const auto* named = std::get_if<f::PreferenceConstraintView>(&constraint); named != nullptr && !preference.has_value())
    {
        const auto here = static_cast<std::uint32_t>(forall.size());
        add_monitors(shared, step, named->operand(), std::move(forall), shared.preference_positions.at(std::string(named->preference().name())), here, out);
        return;
    }
    auto& monitor = out.emplace_back(Monitor { std::move(forall), preference, depth, 1, Step::formula_of(constraint), {}, {} });
    initial_anchors(constraint, shared.temporal, false, monitor.anchors);
    const auto collect = [&](const auto& self, const f::ConstraintView& view) -> void
    {
        std::visit(
            [&]<typename R>(const urd::index_view<R, f::Repository>& record)
            {
                if constexpr (std::same_as<R, f::StateConstraint>)
                {
                    auto candidate = Candidate { static_cast<std::uint32_t>(record.atom().predicate().index().value), {} };
                    for (const auto term : record.atom().terms())
                    {
                        const auto* parameter = std::get_if<f::ParameterPosition>(&term);
                        candidate.slots.push_back(parameter != nullptr && parameter->value < monitor.forall.size() ? parameter->value : no_slot);
                    }
                    if (std::ranges::find(monitor.candidates, candidate) == monitor.candidates.end())
                        monitor.candidates.push_back(std::move(candidate));
                }
                urd::for_each_child<f::ConstraintTypes, R>(record, [&](const auto& child) { self(self, child); });
            },
            view);
    };
    collect(collect, constraint);
    drop_unread_slots(shared, step, monitor);
}

}

}

#endif
