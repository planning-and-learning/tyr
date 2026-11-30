// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/schedule_recorder.hpp"

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/planning/states/storages/temporal_network.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"
#include "symbolic_nodes.hpp"
#include "tyr/planning/successors/symbolic_solver.hpp"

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

void ScheduleRecorder::begin(const TemporalParts& parts)
{
    m_parts.clear();
    m_global.clear();
    m_consistent = true;
    m_global.push_back(0);
    record(parts);
}

std::uint32_t ScheduleRecorder::duration_of(std::uint32_t start)
{
    const auto it = std::ranges::find(m_parts.durations, start, &DurationVariable::start);
    if (it != m_parts.durations.end())
        return static_cast<std::uint32_t>(it - m_parts.durations.begin());
    m_parts.durations.push_back(DurationVariable { start, open_end });
    return static_cast<std::uint32_t>(m_parts.durations.size() - 1);
}

std::uint32_t ScheduleRecorder::copy_into(const TemporalParts& parts, std::uint32_t node, std::vector<std::uint32_t>& copied)
{
    // Its durations become the recording's: the duration starting at the same happening.
    return planning::copy_expression(parts.nodes,
                                     node,
                                     m_parts.nodes,
                                     0,
                                     copied,
                                     [&](std::uint32_t position) { return duration_of(m_global.at(parts.durations[position].start)); });
}

void ScheduleRecorder::record(const TemporalParts& parts)
{
    const auto& network = parts.network;
    while (m_global.size() < network.size())
        m_global.push_back(static_cast<std::uint32_t>(m_parts.network.add_timepoint()));
    for (std::size_t i = 0; i < network.size(); ++i)
        for (std::size_t j = 0; j < network.size(); ++j)
        {
            const auto bound = network.distance(i, j);
            if (i != j && bound.value != TemporalNetwork::infinity && !m_parts.network.constrain(m_global[i], m_global[j], bound))
                m_consistent = false;
        }
    for (const auto& duration : parts.durations)
    {
        const auto index = duration_of(m_global.at(duration.start));
        if (duration.end != open_end)
            m_parts.durations[index].end = m_global.at(duration.end);
    }
    for (const auto& open : parts.open)
    {
        const auto index = duration_of(m_global.at(open.start));
        const auto existing = std::ranges::find(m_parts.open, index, &OpenAction::duration);
        if (existing == m_parts.open.end())
            m_parts.open.push_back(OpenAction { open.action, m_global.at(open.start), open.min_duration, open.max_duration, index });
        else
        {
            existing->min_duration = TemporalBound::tighter_lower(existing->min_duration, open.min_duration);
            existing->max_duration = TemporalBound::tighter_upper(existing->max_duration, open.max_duration);
        }
    }
    auto copied = std::vector<std::uint32_t>(parts.nodes.size(), unassigned_node);
    for (const auto& constraint : parts.constraints)
    {
        const auto left = copy_into(parts, constraint.left, copied);
        const auto right = copy_into(parts, constraint.right, copied);
        m_parts.constraints.push_back(SymbolicConstraint { constraint.comparator, left, right });
    }
}

void ScheduleRecorder::project(std::span<const std::size_t> kept)
{
    auto global = std::vector<std::uint32_t>();
    for (const auto old : kept)
        global.push_back(m_global.at(old));
    m_global = std::move(global);
}

std::uint32_t ScheduleRecorder::copy_expression(const TemporalParts& parts, std::uint32_t node)
{
    auto copied = std::vector<std::uint32_t>(parts.nodes.size(), unassigned_node);
    return copy_into(parts, node, copied);
}

std::uint32_t ScheduleRecorder::constant(ygg::float_t value)
{
    m_parts.nodes.push_back(SymbolicNumber { value });
    return static_cast<std::uint32_t>(m_parts.nodes.size() - 1);
}

ygg::float_t ScheduleRecorder::value_at(const Schedule& schedule, std::uint32_t node) const { return value_in(m_parts.nodes, node, schedule.variables); }

ScheduleRecorder::Schedule ScheduleRecorder::solve(SymbolicSolver& solver, std::optional<Objective> objective) const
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
    for (std::size_t t = 0; t < m_parts.network.size(); ++t)
        schedule.times.push_back(m_parts.network.earliest_time(t));
    for (std::size_t k = 0; k < m_parts.durations.size(); ++k)
    {
        const auto& duration = m_parts.durations[k];
        if (duration.end != open_end)
            schedule.variables.push_back(schedule.times[duration.end] - schedule.times[duration.start]);
        else
        {
            const auto open = std::ranges::find(m_parts.open, static_cast<std::uint32_t>(k), &OpenAction::duration);
            schedule.variables.push_back(open == m_parts.open.end() ? 0 : open->min_duration.value);
        }
    }
    return schedule;
}

ScheduleRecorder::Schedule ScheduleRecorder::solved_schedule(SymbolicSolver& solver, std::optional<Objective> objective) const
{
    auto model = objective.has_value() ? solver.optimize(m_parts, objective->node, objective->minimize) : solver.schedule(m_parts);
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
            durations[duration.start] = times[duration.end] - times[duration.start];
    return durations;
}

}
