// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_MONITORS_CLOCK_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_MONITORS_CLOCK_HPP_

#include "shared.hpp"

// The clock of a state's monitors: positions stepped, time windows on the temporal network, anchors.
// Private to monitor_program.cpp (one translation unit, its anonymous namespace).

namespace tyr::planning
{

namespace
{

/// The time of the positions stepped: the step count (windows relative to the position, shifted by one per state) in a
/// task without durative actions; a timepoint of the temporal network otherwise, a condition on it decided by the
/// network, by the case otherwise (its side constrains the network; a check tries every case).
struct Clock
{
    bool temporal = false;
    TemporalNetworkBuilder* network = nullptr;
    Timepoint now;
    /// The anchors' timepoints (anchor 0: none, a template's; anchor 1: the origin).
    Timepoints* anchors = nullptr;
    SymbolicCasesBuilder* cases = nullptr;
    bool failed = false;

    /// Whether t_j - t_i ≤ bound.
    bool holds(Timepoint i, Timepoint j, formalism::Bound bound)
    {
        if (i == j)
            return bound.value > 0 || (bound.value == 0 && !bound.strict);
        if (!formalism::Bound::tighter(bound, network->distance(i, j)))
            return true;
        const auto negation = formalism::Bound { -bound.value, !bound.strict };
        if (!formalism::Bound::tighter(negation, network->distance(j, i)))
            return false;
        const auto side = cases->decide(i, j, bound.value, bound.strict);
        if (!(side ? network->constrain(i, j, bound) : network->constrain(j, i, negation)))
            failed = true;
        return side;
    }

    [[nodiscard]] Place place(const Window& window)
    {
        if (window.untimed())
            return Place::INSIDE;
        if (!temporal)
        {
            if (window.lower > 0 || (window.lower == 0 && window.lower_strict))
                return Place::BELOW;
            if (window.upper < 0 || (window.upper == 0 && window.upper_strict))
                return Place::ABOVE;
            return Place::INSIDE;
        }
        const auto anchor = anchors->at(window.anchor.value);
        // t_now - t_anchor ≥ lower ⇔ t_anchor - t_now ≤ -lower.
        if (!holds(now, anchor, formalism::Bound { -window.lower, window.lower_strict }))
            return Place::BELOW;
        if (window.upper != infinity && !holds(anchor, now, formalism::Bound { window.upper, window.upper_strict }))
            return Place::ABOVE;
        return Place::INSIDE;
    }

    /// Whether no later position lies in the window: t_now - t_anchor > upper, as the network decides.
    [[nodiscard]] bool past(const Window& window) const
    {
        if (window.upper == infinity)
            return false;
        if (!temporal)
            return window.upper < 0 || (window.upper == 0 && window.upper_strict);
        const auto anchor = anchors->at(window.anchor.value);
        return anchor != now && !formalism::Bound::tighter(formalism::Bound { -window.upper, !window.upper_strict }, network->distance(now, anchor));
    }

    /// The window of an operator instance made here (a template stepped, a memory entry): anchored at this timepoint in a
    /// task with durative actions where it reads time; anchor 1 (an instance, its window relative to the state)
    /// otherwise.
    [[nodiscard]] Window anchored(Window window) const
    {
        window.anchor = instance_anchor;
        if (!temporal || window.untimed())
            return window;
        auto number = window.anchor.value;
        while (number < anchors->size() && (*anchors)[number] != now)
            ++number;
        if (number == anchors->size())
            anchors->push_back(now);
        window.anchor = Anchor(number);
        return window;
    }

    /// A window's continuation at the next position: shifted by one state without durative actions (inside for good
    /// once its lower bound is reached).
    [[nodiscard]] Window next(Window window) const
    {
        if (temporal || window.untimed())
            return window;
        window.lower -= 1;
        window.upper -= 1;
        if (window.lower < 0)
        {
            window.lower = 0;
            window.lower_strict = false;
        }
        return window;
    }
};

/// The clock of a state's monitors over `network` (its temporal part's, or a check's copy of it): the part's latest
/// happening and anchors (a task without durative actions counts states).
Clock clock_of(const Shared& shared, Timepoints& anchors, const TimelineBuilder* parts, TemporalNetworkBuilder* network, SymbolicCasesBuilder* cases)
{
    anchors.assign(2, Timepoint(0));
    auto clock = Clock { shared.temporal && parts != nullptr, network, Timepoint(0), &anchors, cases, false };
    if (!clock.temporal)
        return clock;
    clock.now = parts->frontier.latest;
    for (const auto& anchor : parts->frontier.anchors)
    {
        anchors.resize(std::max<std::size_t>(anchors.size(), anchor.variable + 1), Timepoint(0));
        anchors[anchor.variable] = anchor.timepoint;
    }
    return clock;
}

}

}

#endif
