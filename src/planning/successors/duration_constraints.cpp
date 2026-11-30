// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/duration_constraints.hpp"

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
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

namespace
{
/// An expression a·d + b in at most one duration d not fixed yet (none read: `variable` none, a 0).
struct Linear
{
    std::optional<DurationPosition> variable;
    ygg::float_t a = 0;
    ygg::float_t b = 0;

    static Linear constant(ygg::float_t value) { return Linear { std::nullopt, 0, value }; }

    static Linear of(DurationPosition variable) { return Linear { variable, 1, 0 }; }

    [[nodiscard]] bool is_constant() const noexcept { return !variable.has_value(); }
};

/// The sum of two linear forms (their difference where `sign` is -1): linear where they read the same duration or one
/// reads none, none where they read two.
std::optional<Linear> sum(const Linear& left, const Linear& right, ygg::float_t sign)
{
    if (!left.is_constant() && !right.is_constant() && *left.variable != *right.variable)
        return std::nullopt;
    return Linear { left.is_constant() ? right.variable : left.variable, left.a + (sign * right.a), left.b + (sign * right.b) };
}

/// The product of two linear forms: linear where one of them is a number, none (nonlinear) otherwise.
std::optional<Linear> product(const Linear& left, const Linear& right)
{
    if (left.is_constant())
        return Linear { right.variable, left.b * right.a, left.b * right.b };
    if (right.is_constant())
        return Linear { left.variable, left.a * right.b, left.b * right.b };
    return std::nullopt;
}

/// The quotient of two linear forms: linear where the divisor is a nonzero number; none otherwise (nonlinear, or a
/// division by zero, which the solver rules out).
std::optional<Linear> quotient(const Linear& left, const Linear& right)
{
    if (!right.is_constant() || right.b == 0)
        return std::nullopt;
    return Linear { left.variable, left.a / right.b, left.b / right.b };
}

/// The linear form of an expression in at most one duration not fixed yet (a fixed one is its number); none where it is
/// nonlinear in one or reads several.
struct LinearAlgebra
{
    using Value = std::optional<Linear>;

    const TimelineBuilder* parts;

    Value number(ygg::float_t value) const { return Linear::constant(value); }

    Value duration(DurationPosition position) const
    {
        const auto value = fixed_duration(*parts, position);
        if (value.has_value())
            return Linear::constant(*value);
        return Linear::of(position);
    }

    Value operation(formalism::ArithmeticOperatorKind operation, const Value& left, const Value& right) const
    {
        if (!left.has_value() || !right.has_value())
            return std::nullopt;
        switch (operation)
        {
            case formalism::ArithmeticOperatorKind::Add:
                return sum(*left, *right, 1);
            case formalism::ArithmeticOperatorKind::Sub:
                return sum(*left, *right, -1);
            case formalism::ArithmeticOperatorKind::Mul:
                return product(*left, *right);
            case formalism::ArithmeticOperatorKind::Div:
                return quotient(*left, *right);
        }
        return std::nullopt;
    }
};

/// The linear form of the node `node` of `parts` (LinearAlgebra).
std::optional<Linear> linear_of(const TimelineBuilder& parts, SymbolicNodePosition node) { return fold(parts.nodes, node, LinearAlgebra { &parts }); }

/// Bounds the duration `variable` by `comparator value` (formalism::bounds_of; not !=): its open action's bounds while it runs,
/// the network between its start and end once it ended. False if inconsistent.
bool bound_duration(TimelineBuilder& parts, DurationPosition variable, formalism::BooleanOperatorKind comparator, ygg::float_t value)
{
    const auto [lower, upper, strict] = formalism::bounds_of(comparator);
    const auto& duration = parts.durations[variable.value];
    if (duration.end == open_end)
    {
        const auto open = std::ranges::find_if(parts.open, [&](const OpenAction& action) { return action.duration == variable; });
        if (open == parts.open.end())
            throw std::logic_error("fold_symbolic_constraints: a running duration without its open action.");
        if (upper)
            open->max_duration = TemporalBound::tighter_upper(open->max_duration, TemporalBound { value, strict });
        if (lower)
            open->min_duration = TemporalBound::tighter_lower(open->min_duration, TemporalBound { value, strict });
        return TemporalBound::admits(open->min_duration, open->max_duration);
    }
    if (upper && !parts.network.constrain(duration.start, duration.end, TemporalBound { value, strict }))
        return false;
    return !lower || parts.network.constrain(duration.end, duration.start, TemporalBound { -value, strict });
}
}

std::optional<ygg::float_t> number_of(const TimelineBuilder& parts, SymbolicNodePosition node)
{
    return fold(parts.nodes, node, NumberAlgebra { [&](DurationPosition variable) { return fixed_duration(parts, variable); } });
}

bool fold_symbolic_constraints(TimelineBuilder& parts)
{
    auto kept = std::size_t { 0 };
    for (std::size_t i = 0; i < parts.constraints.size(); ++i)
    {
        const auto constraint = parts.constraints[i];
        const auto left = linear_of(parts, constraint.left);
        const auto right = linear_of(parts, constraint.right);
        auto keep = true;
        if (left.has_value() && right.has_value() && (!left->variable || !right->variable || *left->variable == *right->variable))
        {
            // left - right comparator 0: a * d + b comparator 0.
            const auto variable = left->variable.has_value() ? left->variable : right->variable;
            const auto a = left->a - right->a;
            const auto b = left->b - right->b;
            if (!variable.has_value() || a == 0)
            {
                if (!formalism::apply(constraint.comparator, b, ygg::float_t { 0 }))
                    return false;
                keep = false;
            }
            else if (constraint.comparator != formalism::BooleanOperatorKind::Ne)
            {
                const auto comparator = a < 0 ? formalism::flipped(constraint.comparator) : constraint.comparator;
                if (!bound_duration(parts, *variable, comparator, -b / a))
                    return false;
                keep = false;
            }
        }
        if (keep)
            parts.constraints[kept++] = constraint;
    }
    parts.constraints.resize(kept);
    return true;
}

void settle_pending_total_cost(TimelineBuilder& parts, ygg::float_t& total_cost)
{
    if (!parts.pending_total_cost.has_value())
        return;
    if (const auto fixed = number_of(parts, *parts.pending_total_cost); fixed.has_value())
    {
        total_cost += *fixed;
        parts.pending_total_cost.reset();
    }
}

namespace
{
/// A value within a bound's interval [lower, upper] (strict ends inside it): its point where it is one, its middle where
/// it is bounded, one past its lower end otherwise.
ygg::float_t within(TemporalBound lower, TemporalBound upper)
{
    if (upper.value == temporal_infinity)
        return lower.value + 1;
    if (!lower.strict && !upper.strict && lower.value == upper.value)
        return lower.value;
    return (lower.value + upper.value) / 2;
}
}

std::optional<std::vector<ygg::float_t>> symbolic_witness(const TimelineBuilder& parts, Z3Solver& solver, ScheduleProgram& program)
{
    auto durations = std::vector<ygg::float_t>(parts.durations.size(), 0);
    if (parts.constraints.empty())
    {
        // Every constraint folded into a duration's bounds: a value within each is a schedule of the comparisons.
        for (std::size_t k = 0; k < parts.durations.size(); ++k)
        {
            const auto& duration = parts.durations[k];
            if (duration.end == open_end)
            {
                const auto open = std::ranges::find(parts.open, DurationPosition(static_cast<DurationPosition::value_type>(k)), &OpenAction::duration);
                durations[k] = open == parts.open.end() ? 0 : within(open->min_duration, open->max_duration);
            }
            else
            {
                const auto lower = parts.network.distance(duration.end, duration.start);
                durations[k] = within(TemporalBound { -lower.value, lower.strict }, parts.network.distance(duration.start, duration.end));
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
    auto values = std::vector<ygg::float_t>();
    // At the schedule every duration has its value.
    const auto at_schedule = [&](DurationPosition position) { return std::optional(durations[position.value]); };
    for (const auto& value : parts.values)
        values.push_back(*fold(parts.nodes, value.node, NumberAlgebra { at_schedule }));
    return values;
}

}
