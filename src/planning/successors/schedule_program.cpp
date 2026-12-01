// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/schedule_program.hpp"

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

namespace tyr::planning
{

void ScheduleProgram::assign(const TimelineBuilder& timeline)
{
    const auto& network = timeline.network;
    timepoints = static_cast<std::uint32_t>(network.size());
    differences.clear();
    for (std::uint32_t i = 0; i < timepoints; ++i)
        for (std::uint32_t j = 0; j < timepoints; ++j)
        {
            const auto bound = network.distance(Timepoint(i), Timepoint(j));
            if (i != j && bound.value != formalism::infinity)
                differences.push_back(Difference { Timepoint(i), Timepoint(j), bound });
        }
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
    auto reads = std::vector<bool>();
    auto linear_nodes = std::vector<bool>();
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

}
