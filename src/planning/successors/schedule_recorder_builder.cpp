// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/schedule_recorder_builder.hpp"
#include "tyr/planning/states/state_symbol_repository.hpp"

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

namespace planning = tyr::planning;
namespace formalism = tyr::formalism;

template<typename C>
void urd::builder<planning::ScheduleRecorder, C>::begin(const urd::builder<planning::Timeline, C>& start)
{
    urd::clear_fields(*this);
    consistent = true;
    global.push_back(planning::Timepoint(0));
    record(start);
}

template<typename C>
planning::DurationPosition urd::builder<planning::ScheduleRecorder, C>::duration_of(planning::Timepoint start)
{
    const auto it = std::ranges::find(timeline.durations, start, &planning::DurationVariable::start);
    if (it != timeline.durations.end())
        return planning::DurationPosition(static_cast<planning::DurationPosition::value_type>(it - timeline.durations.begin()));
    timeline.durations.push_back(planning::DurationVariable { start, planning::open_end });
    return planning::DurationPosition(static_cast<planning::DurationPosition::value_type>(timeline.durations.size() - 1));
}

template<typename C>
planning::SymbolicNodePosition urd::builder<planning::ScheduleRecorder, C>::import_into(const urd::builder<planning::Timeline, C>& parts, planning::SymbolicNodePosition node, std::vector<planning::SymbolicNodePosition>& copied)
{
    // Its durations become the recording's: the duration starting at the same happening.
    return planning::import_expression(parts.nodes,
                                     node,
                                     timeline.nodes,
                                     0,
                                     copied,
                                     [&](planning::DurationPosition position) { return duration_of(global.at(parts.durations[position.value].start.value)); });
}

template<typename C>
void urd::builder<planning::ScheduleRecorder, C>::record(const urd::builder<planning::Timeline, C>& parts)
{
        while (global.size() < parts.network.size())
        global.push_back(timeline.network.add_timepoint());
    if (!timeline.network.include(parts.network, global))
        consistent = false;
    for (const auto& duration : parts.durations)
    {
        const auto index = duration_of(global.at(duration.start.value));
        if (duration.end != planning::open_end)
            timeline.durations[index.value].end = global.at(duration.end.value);
    }
    for (const auto& open : parts.open)
    {
        const auto index = duration_of(global.at(open.start.value));
        const auto existing = std::ranges::find(timeline.open, index, &planning::OpenAction::duration);
        if (existing == timeline.open.end())
            timeline.open.push_back(planning::OpenAction { open.action, global.at(open.start.value), open.min_duration, open.max_duration, index });
        else
        {
            existing->min_duration = formalism::Bound::tighter_lower(existing->min_duration, open.min_duration);
            existing->max_duration = formalism::Bound::tighter_upper(existing->max_duration, open.max_duration);
        }
    }
    auto copied = std::vector<planning::SymbolicNodePosition>(parts.nodes.size(), planning::unassigned_node);
    for (const auto& constraint : parts.constraints)
    {
        const auto left = import_into(parts, constraint.left, copied);
        const auto right = import_into(parts, constraint.right, copied);
        timeline.constraints.push_back(planning::SymbolicConstraint { constraint.comparator, left, right });
    }
}

template<typename C>
void urd::builder<planning::ScheduleRecorder, C>::project(std::span<const planning::Timepoint> kept)
{
    // Each kept timepoint's global one, in their new order (not the old one's: from a copy).
    auto projected = std::vector<planning::Timepoint>();
    for (const auto old : kept)
        projected.push_back(global.at(old.value));
    global.assign(projected.begin(), projected.end());
}

template<typename C>
planning::SymbolicNodePosition urd::builder<planning::ScheduleRecorder, C>::import_expression(const urd::builder<planning::Timeline, C>& parts, planning::SymbolicNodePosition node)
{
    auto copied = std::vector<planning::SymbolicNodePosition>(parts.nodes.size(), planning::unassigned_node);
    return import_into(parts, node, copied);
}

template<typename C>
planning::SymbolicNodePosition urd::builder<planning::ScheduleRecorder, C>::constant(ygg::float_t value)
{
    timeline.nodes.push_back(planning::SymbolicNumber { value });
    return planning::SymbolicNodePosition(static_cast<planning::SymbolicNodePosition::value_type>(timeline.nodes.size() - 1));
}

template<typename C>
ygg::float_t urd::builder<planning::ScheduleRecorder, C>::value_at(const Schedule& schedule, planning::SymbolicNodePosition node) const
{
    // At a schedule every duration has its value.
    return planning::fold(timeline.nodes, node, planning::NumberAlgebra { [&](planning::DurationPosition position) { return schedule.variables[position.value]; } });
}

template<typename C>
typename urd::builder<planning::ScheduleRecorder, C>::Schedule urd::builder<planning::ScheduleRecorder, C>::solve(planning::Z3Solver& solver, std::optional<Objective> objective) const
{
    if (!consistent)
        throw std::invalid_argument("schedule: no schedule meets the plan's temporal constraints.");
    auto schedule = (timeline.constraints.empty() && !objective.has_value()) ? earliest_schedule() : solved_schedule(solver, objective);
    if (!timeline.network.admits(schedule.times))
        throw std::invalid_argument("schedule: the schedule found violates a bound of the plan's temporal network.");
    schedule.durations = durations_by_start(schedule.times);
    return schedule;
}

template<typename C>
typename urd::builder<planning::ScheduleRecorder, C>::Schedule urd::builder<planning::ScheduleRecorder, C>::earliest_schedule() const
{
    // The network's earliest times are a schedule (the open durations' bounds are their own: their ends are none of its
    // timepoints); an open duration takes its lower bound.
    auto schedule = Schedule {};
    for (std::uint32_t t = 0; t < timeline.network.size(); ++t)
        schedule.times.push_back(timeline.network.earliest_time(planning::Timepoint(t)));
    for (std::size_t k = 0; k < timeline.durations.size(); ++k)
    {
        const auto& duration = timeline.durations[k];
        if (duration.end != planning::open_end)
            schedule.variables.push_back(schedule.times[duration.end.value] - schedule.times[duration.start.value]);
        else
        {
            const auto open = std::ranges::find(timeline.open, planning::DurationPosition(static_cast<planning::DurationPosition::value_type>(k)), &planning::OpenAction::duration);
            schedule.variables.push_back(open == timeline.open.end() ? 0 : open->min_duration.value);
        }
    }
    return schedule;
}

template<typename C>
typename urd::builder<planning::ScheduleRecorder, C>::Schedule urd::builder<planning::ScheduleRecorder, C>::solved_schedule(planning::Z3Solver& solver, std::optional<Objective> objective) const
{
    auto program = planning::ScheduleProgram();
    program.assign(timeline);
    auto model = objective.has_value() ? solver.optimize(program, objective->node, objective->minimize) : solver.schedule(program);
    if (!model.has_value())
        throw std::invalid_argument("schedule: no schedule meets the plan's constraints over durations.");
    auto schedule = Schedule {};
    schedule.times = std::move(model->times);
    schedule.variables = std::move(model->durations);
    schedule.optimal = model->optimal;
    return schedule;
}

template<typename C>
std::vector<ygg::float_t> urd::builder<planning::ScheduleRecorder, C>::durations_by_start(std::span<const ygg::float_t> times) const
{
    auto durations = std::vector<ygg::float_t>(times.size(), std::numeric_limits<ygg::float_t>::quiet_NaN());
    for (const auto& duration : timeline.durations)
        if (duration.end != planning::open_end)
            durations[duration.start.value] = times[duration.end.value] - times[duration.start.value];
    return durations;
}

template struct urd::builder<planning::ScheduleRecorder, planning::StateSymbolRepository>;
