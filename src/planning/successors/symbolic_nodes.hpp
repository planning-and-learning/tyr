// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_SYMBOLIC_NODES_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_SYMBOLIC_NODES_HPP_

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/timeline_builder.hpp"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

// The numbers an expression of durations is (algebras of fold, temporal_parts.hpp), shared by the symbolic components
// (scope, constraints, recorder). Private to tyr's sources.

namespace tyr::planning
{

/// A duration's value where its bounds fix it: its open action's (equal, not strict), or, once its action ended, the
/// network's between its start and end.
inline std::optional<ygg::float_t> fixed_duration(const TimelineBuilder& parts, DurationPosition variable)
{
    if (variable.value >= parts.durations.size())
        return std::nullopt;
    const auto& duration = parts.durations[variable.value];
    if (duration.end == open_end)
    {
        const auto open = std::ranges::find_if(parts.open, [&](const OpenAction& action) { return action.duration == variable; });
        if (open != parts.open.end() && !open->min_duration.strict && !open->max_duration.strict && open->min_duration.value == open->max_duration.value)
            return open->min_duration.value;
        return std::nullopt;
    }
    const auto upper = parts.network.distance(duration.start, duration.end);
    const auto lower = parts.network.distance(duration.end, duration.start);
    if (!upper.strict && !lower.strict && upper.value == -lower.value)
        return upper.value;
    return std::nullopt;
}

/// An expression's number where every duration it reads has a value (`duration_value(position)`: its value, none where
/// it has none; at a schedule, every one has): none where one has none. Folded over a pool: fold(nodes, node,
/// NumberAlgebra { lookup }).
template<typename Duration>
struct NumberAlgebra
{
    using Value = std::optional<ygg::float_t>;

    Duration duration_value;

    Value number(ygg::float_t value) const { return value; }

    Value duration(DurationPosition position) const { return duration_value(position); }

    Value operation(formalism::ArithmeticOperatorKind operation, const Value& left, const Value& right) const
    {
        if (!left.has_value() || !right.has_value())
            return std::nullopt;
        return formalism::apply(operation, *left, *right);
    }
};

}

#endif
