// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/schedule_recorder.hpp"

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "symbolic_nodes.hpp"
#include "tyr/planning/successors/schedule_program.hpp"
#include "tyr/planning/successors/z3_solver.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

void ScheduleRecorder::begin(const TimelineBuilder& parts)
{
    m_parts.clear();
    m_global.clear();
    m_consistent = true;
    m_global.push_back(Timepoint(0));
    record(parts);
}

DurationPosition ScheduleRecorder::duration_of(Timepoint start)
{
    const auto it = std::ranges::find(m_parts.durations, start, &DurationVariable::start);
    if (it != m_parts.durations.end())
        return DurationPosition(static_cast<DurationPosition::value_type>(it - m_parts.durations.begin()));
    m_parts.durations.push_back(DurationVariable { start, open_end });
    return DurationPosition(static_cast<DurationPosition::value_type>(m_parts.durations.size() - 1));
}

SymbolicNodePosition ScheduleRecorder::import_into(const TimelineBuilder& parts, SymbolicNodePosition node, std::vector<SymbolicNodePosition>& copied)
{
    // Its durations become the recording's: the duration starting at the same happening.
    return planning::import_expression(parts.nodes,
                                     node,
                                     m_parts.nodes,
                                     0,
                                     copied,
                                     [&](DurationPosition position) { return duration_of(m_global.at(parts.durations[position.value].start.value)); });
}

void ScheduleRecorder::record(const TimelineBuilder& parts)
{
    const auto& network = parts.network;
    while (m_global.size() < network.size())
        m_global.push_back(m_parts.network.add_timepoint());
    for (std::uint32_t i = 0; i < network.size(); ++i)
        for (std::uint32_t j = 0; j < network.size(); ++j)
        {
            const auto bound = network.distance(Timepoint(i), Timepoint(j));
            if (i != j && bound.value != temporal_infinity && !m_parts.network.constrain(m_global[i], m_global[j], bound))
                m_consistent = false;
        }
    for (const auto& duration : parts.durations)
    {
        const auto index = duration_of(m_global.at(duration.start.value));
        if (duration.end != open_end)
            m_parts.durations[index.value].end = m_global.at(duration.end.value);
    }
    for (const auto& open : parts.open)
    {
        const auto index = duration_of(m_global.at(open.start.value));
        const auto existing = std::ranges::find(m_parts.open, index, &OpenAction::duration);
        if (existing == m_parts.open.end())
            m_parts.open.push_back(OpenAction { open.action, m_global.at(open.start.value), open.min_duration, open.max_duration, index });
        else
        {
            existing->min_duration = TemporalBound::tighter_lower(existing->min_duration, open.min_duration);
            existing->max_duration = TemporalBound::tighter_upper(existing->max_duration, open.max_duration);
        }
    }
    auto copied = std::vector<SymbolicNodePosition>(parts.nodes.size(), unassigned_node);
    for (const auto& constraint : parts.constraints)
    {
        const auto left = import_into(parts, constraint.left, copied);
        const auto right = import_into(parts, constraint.right, copied);
        m_parts.constraints.push_back(SymbolicConstraint { constraint.comparator, left, right });
    }
}

void ScheduleRecorder::project(std::span<const Timepoint> kept)
{
    auto global = std::vector<Timepoint>();
    for (const auto old : kept)
        global.push_back(m_global.at(old.value));
    m_global = std::move(global);
}

SymbolicNodePosition ScheduleRecorder::import_expression(const TimelineBuilder& parts, SymbolicNodePosition node)
{
    auto copied = std::vector<SymbolicNodePosition>(parts.nodes.size(), unassigned_node);
    return import_into(parts, node, copied);
}

SymbolicNodePosition ScheduleRecorder::constant(ygg::float_t value)
{
    m_parts.nodes.push_back(SymbolicNumber { value });
    return SymbolicNodePosition(static_cast<SymbolicNodePosition::value_type>(m_parts.nodes.size() - 1));
}

ygg::float_t ScheduleRecorder::value_at(const Schedule& schedule, SymbolicNodePosition node) const
{
    // At a schedule every duration has its value.
    return *fold(m_parts.nodes, node, NumberAlgebra { [&](DurationPosition position) { return std::optional(schedule.variables[position.value]); } });
}

ScheduleRecorder::Schedule ScheduleRecorder::solve(Z3Solver& solver, std::optional<Objective> objective) const
{
    if (!m_consistent)
        throw std::invalid_argument("schedule: no schedule meets the plan's temporal constraints.");
    auto schedule = (m_parts.constraints.empty() && !objective.has_value()) ? earliest_schedule() : solved_schedule(solver, objective);
    if (!m_parts.network.admits(schedule.times))
        throw std::invalid_argument("schedule: the schedule found violates a bound of the plan's temporal network.");
    schedule.durations = durations_by_start(schedule.times);
    return schedule;
}

ScheduleRecorder::Schedule ScheduleRecorder::earliest_schedule() const
{
    // The network's earliest times are a schedule (the open durations' bounds are their own: their ends are none of its
    // timepoints); an open duration takes its lower bound.
    auto schedule = Schedule {};
    for (std::uint32_t t = 0; t < m_parts.network.size(); ++t)
        schedule.times.push_back(m_parts.network.earliest_time(Timepoint(t)));
    for (std::size_t k = 0; k < m_parts.durations.size(); ++k)
    {
        const auto& duration = m_parts.durations[k];
        if (duration.end != open_end)
            schedule.variables.push_back(schedule.times[duration.end.value] - schedule.times[duration.start.value]);
        else
        {
            const auto open = std::ranges::find(m_parts.open, DurationPosition(static_cast<DurationPosition::value_type>(k)), &OpenAction::duration);
            schedule.variables.push_back(open == m_parts.open.end() ? 0 : open->min_duration.value);
        }
    }
    return schedule;
}

ScheduleRecorder::Schedule ScheduleRecorder::solved_schedule(Z3Solver& solver, std::optional<Objective> objective) const
{
    auto program = ScheduleProgram();
    program.assign(m_parts);
    auto model = objective.has_value() ? solver.optimize(program, objective->node, objective->minimize) : solver.schedule(program);
    if (!model.has_value())
        throw std::invalid_argument("schedule: no schedule meets the plan's constraints over durations.");
    auto schedule = Schedule {};
    schedule.times = std::move(model->times);
    schedule.variables = std::move(model->durations);
    schedule.optimal = model->optimal;
    return schedule;
}

std::vector<ygg::float_t> ScheduleRecorder::durations_by_start(std::span<const ygg::float_t> times) const
{
    auto durations = std::vector<ygg::float_t>(times.size(), std::numeric_limits<ygg::float_t>::quiet_NaN());
    for (const auto& duration : m_parts.durations)
        if (duration.end != open_end)
            durations[duration.start.value] = times[duration.end.value] - times[duration.start.value];
    return durations;
}

}
