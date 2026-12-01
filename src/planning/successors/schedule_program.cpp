// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/schedule_program.hpp"

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/successors/z3_solver.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

void ScheduleProgram::assign(const TimelineBuilder& timeline)
{
    const auto& network = timeline.network;
    timepoints = static_cast<std::uint32_t>(network.size());
    differences.clear();
    network.for_each_bound([&](Timepoint from, Timepoint to, formalism::Bound bound) { differences.push_back(Difference { from, to, bound }); });
    durations.clear();
    for (std::size_t k = 0; k < timeline.durations.size(); ++k)
    {
        const auto& variable = timeline.durations[k];
        auto duration = Duration { variable.start, variable.end, formalism::Bound { 0, false }, formalism::unbounded };
        if (variable.end == open_end)
            for (const auto& open : timeline.open)
                if (open.duration.value == k)
                {
                    duration.min = formalism::Bound::tighter_lower(duration.min, open.min_duration);
                    duration.max = formalism::Bound::tighter_upper(duration.max, open.max_duration);
                }
        durations.push_back(duration);
    }
    nodes.assign(timeline.nodes.begin(), timeline.nodes.end());
    constraints.assign(timeline.constraints.begin(), timeline.constraints.end());
}

bool ScheduleProgram::linear(SymbolicNodePosition objective) const
{
    // The nodes bottom-up: whether each reads a duration, and whether it is linear in them.
    auto reads = urd::Store<urd::sequence<bool>>();
    auto linear_nodes = urd::Store<urd::sequence<bool>>();
    for (const auto& node : nodes)
    {
        const auto* operation = std::get_if<SymbolicOperation>(&node);
        if (operation == nullptr)
        {
            reads.push_back(std::holds_alternative<SymbolicDuration>(node));
            linear_nodes.push_back(true);
            continue;
        }
        const auto left = operation->left.value;
        const auto right = operation->right.value;
        const auto product_of_durations = operation->operation == formalism::ArithmeticOperatorKind::Mul && reads[left] && reads[right];
        const auto division_by_duration = operation->operation == formalism::ArithmeticOperatorKind::Div && reads[right];
        reads.push_back(reads[left] || reads[right]);
        linear_nodes.push_back(linear_nodes[left] && linear_nodes[right] && !product_of_durations && !division_by_duration);
    }
    return linear_nodes.at(objective.value)
           && std::ranges::all_of(constraints,
                                  [&](const SymbolicConstraint& constraint) { return linear_nodes[constraint.left.value] && linear_nodes[constraint.right.value]; });
}

std::optional<urd::Store<urd::sequence<ygg::float_t>>> symbolic_witness(const TimelineBuilder& parts, Z3Solver& solver, ScheduleProgram& program)
{
    auto durations = urd::Store<urd::sequence<ygg::float_t>>(parts.durations.size(), 0);
    if (parts.constraints.empty())
    {
        // Every constraint folded into a duration's bounds: a value within each is a schedule of the comparisons.
        for (std::size_t k = 0; k < parts.durations.size(); ++k)
        {
            const auto& duration = parts.durations[k];
            if (duration.end == open_end)
            {
                const auto* open = parts.open_of(DurationPosition(static_cast<DurationPosition::value_type>(k)));
                durations[k] = open == nullptr ? 0 : formalism::Bound::within(open->min_duration, open->max_duration);
            }
            else
            {
                const auto lower = parts.network.distance(duration.end, duration.start);
                durations[k] = formalism::Bound::within(formalism::Bound { -lower.value, lower.strict }, parts.network.distance(duration.start, duration.end));
            }
        }
    }
    else
    {
        program.assign(parts);
        auto model = solver.schedule(program);
        if (!model.has_value())
            return std::nullopt;
        durations = std::move(model->durations);
    }
    auto values = urd::Store<urd::sequence<ygg::float_t>>();
    // At the schedule every duration has its value.
    const auto at_schedule = [&](DurationPosition position) { return durations[position.value]; };
    for (const auto& value : parts.values)
        values.push_back(fold(parts.nodes, value.node, NumberAlgebra { {}, at_schedule }));
    return values;
}


}
