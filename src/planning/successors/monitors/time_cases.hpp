// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_MONITORS_TIME_CASES_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_MONITORS_TIME_CASES_HPP_

#include "bindings.hpp"

// Time in checks: the anchors renumbered, each case of the time conditions the network leaves open.
// Private to monitor_program.cpp (one translation unit, its anonymous namespace).

namespace tyr::planning
{

namespace
{

/// The anchors of `parts` (the network's: from 2) renumbered in the order they occur, and the temporal part's anchor roles
/// made the same.
template<TaskKind Kind>
void settle_anchors(typename MonitorProgram<Kind>::Impl& impl, const Timepoints& timepoints, MonitorsBuilder<Kind>& parts, TimelineBuilder& temporal)
{
    auto order = impl.buffers.template draw<List>();
    order->assign({ 0, 1 });
    for (auto& entry : parts.entries)
        for (auto& anchor : entry.anchors)
        {
            if (anchor.value < 2)
                continue;
            auto position = std::ranges::find(*order, anchor.value);
            if (position == order->end())
                position = order->insert(order->end(), anchor.value);
            anchor = Anchor(static_cast<Anchor::value_type>(position - order->begin()));
        }
    temporal.frontier.anchors.clear();
    for (std::uint32_t position = 2; position < order->size(); ++position)
        temporal.frontier.anchors.push_back(FrontierEntry { position, timepoints.at((*order)[position]) });
}

/// Calls `evaluate(clock) -> bool` in each case of the time conditions it reads that the state's temporal network does
/// not decide (each case on a copy of the network, its sides constraining it; a case the network rules out skipped),
/// until it returns true: whether it did. Once, without a network, in a task without durative actions.
template<TaskKind Kind, typename Evaluate>
bool for_each_time_case(const Shared<Kind>& shared, typename MonitorProgram<Kind>::Impl& impl, const TimelineBuilder& parts, Evaluate evaluate)
{
    auto timepoints = impl.buffers.template draw<Timepoints>();
    if (!shared.temporal)
    {
        auto clock = clock_of(shared.temporal, *timepoints, nullptr, nullptr, nullptr);
        return evaluate(clock);
    }
    auto network = impl.buffers.template draw<TemporalNetworkBuilder>();
    auto cases = impl.buffers.template draw<SymbolicCases>();
    auto sides = impl.buffers.template draw<std::vector<std::uint8_t>>();
    auto pending = impl.buffers.template draw<std::vector<urd::handle<std::vector<std::uint8_t>>>>();
    while (true)
    {
        cases->begin(*sides);
        *network = parts.network;
        auto clock = clock_of(shared.temporal, *timepoints, &parts, network.get(), cases.get());
        if (evaluate(clock) && !clock.failed)
            return true;
        // The other leaves of the tree of decisions: the case's sides up to a decision past them, that decision holding.
        for (auto last = cases->decided; last > sides->size(); --last)
        {
            auto child = impl.buffers.template draw<std::vector<std::uint8_t>>();
            child->assign(sides->begin(), sides->end());
            child->resize(last - 1, 0);
            child->push_back(1);
            pending->push_back(std::move(child));
        }
        if (pending->empty())
            return false;
        sides->assign(pending->back()->begin(), pending->back()->end());
        pending->pop_back();
    }
}

}

}

#endif
