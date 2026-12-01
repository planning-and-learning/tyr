// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/timeline_builder.hpp"

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/bound.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <yggdrasil/core/config.hpp>

namespace planning = tyr::planning;
namespace formalism = tyr::formalism;

namespace tyr::planning
{
namespace
{
/// An expression a·d + b in at most one duration d not fixed yet (none read: `variable` none, a 0), or not one (`linear`
/// false: it reads two durations, multiplies two that read one, or divides by one or by zero, which the solver rules
/// out). Its operators compute the form of an operation on two.
struct Linear
{
    std::optional<DurationPosition> variable;
    ygg::float_t a = 0;
    ygg::float_t b = 0;
    bool linear = true;

    static Linear constant(ygg::float_t value) { return Linear { std::nullopt, 0, value }; }

    static Linear of(DurationPosition variable) { return Linear { variable, 1, 0 }; }

    static Linear nonlinear() { return Linear { std::nullopt, 0, 0, false }; }

    [[nodiscard]] bool is_constant() const noexcept { return !variable.has_value(); }

    friend Linear operator+(const Linear& left, const Linear& right) { return sum(left, right, 1); }

    friend Linear operator-(const Linear& left, const Linear& right) { return sum(left, right, -1); }

    friend Linear operator*(const Linear& left, const Linear& right)
    {
        if (!left.linear || !right.linear || (!left.is_constant() && !right.is_constant()))
            return nonlinear();
        if (left.is_constant())
            return Linear { right.variable, left.b * right.a, left.b * right.b };
        return Linear { left.variable, left.a * right.b, left.b * right.b };
    }

    friend Linear operator/(const Linear& left, const Linear& right)
    {
        if (!left.linear || !right.linear || !right.is_constant() || right.b == 0)
            return nonlinear();
        return Linear { left.variable, left.a / right.b, left.b / right.b };
    }

private:
    /// left + sign * right.
    static Linear sum(const Linear& left, const Linear& right, ygg::float_t sign)
    {
        if (!left.linear || !right.linear || (!left.is_constant() && !right.is_constant() && *left.variable != *right.variable))
            return nonlinear();
        return Linear { left.is_constant() ? right.variable : left.variable, left.a + (sign * right.a), left.b + (sign * right.b) };
    }
};

/// The linear form of an expression in the durations not fixed yet (a fixed one is its number).
template<typename C>
struct LinearAlgebra : formalism::OperatorAlgebra
{
    using Value = Linear;

    const urd::builder<Timeline, C>* parts;

    Value number(ygg::float_t value) const { return Linear::constant(value); }

    Value duration(DurationPosition position) const
    {
        const auto value = parts->fixed_duration(position);
        if (value.has_value())
            return Linear::constant(*value);
        return Linear::of(position);
    }
};

}
}

template<typename C>
const planning::OpenAction* urd::builder<planning::Timeline, C>::open_of(planning::DurationPosition variable) const
{
    const auto open = std::ranges::find(this->open, variable, &planning::OpenAction::duration);
    return open == this->open.end() ? nullptr : &*open;
}

template<typename C>
std::optional<ygg::float_t> urd::builder<planning::Timeline, C>::fixed_duration(planning::DurationPosition variable) const
{
    if (variable.value >= durations.size())
        return std::nullopt;
    const auto& duration = durations[variable.value];
    if (duration.end == planning::open_end)
    {
        const auto* open = open_of(variable);
        return open == nullptr ? std::nullopt : formalism::Bound::point(open->min_duration, open->max_duration);
    }
    const auto lower = network.distance(duration.end, duration.start);
    return formalism::Bound::point(formalism::Bound { -lower.value, lower.strict }, network.distance(duration.start, duration.end));
}

template<typename C>
bool urd::builder<planning::Timeline, C>::bound_duration(planning::DurationPosition variable, formalism::BooleanOperatorKind comparator, ygg::float_t value)
{
    const auto [lower, upper, strict] = formalism::bounds_of(comparator);
    const auto& duration = durations[variable.value];
    if (duration.end == planning::open_end)
    {
        auto* open = const_cast<planning::OpenAction*>(open_of(variable));
        if (open == nullptr)
            throw std::logic_error("Timeline::fold_constraints: a running duration without its open action.");
        if (upper)
            open->max_duration = formalism::Bound::tighter_upper(open->max_duration, formalism::Bound { value, strict });
        if (lower)
            open->min_duration = formalism::Bound::tighter_lower(open->min_duration, formalism::Bound { value, strict });
        return formalism::Bound::admits(open->min_duration, open->max_duration);
    }
    if (upper && !network.constrain(duration.start, duration.end, formalism::Bound { value, strict }))
        return false;
    return !lower || network.constrain(duration.end, duration.start, formalism::Bound { -value, strict });
}

template<typename C>
bool urd::builder<planning::Timeline, C>::fold_constraints()
{
    const auto linear_of = [&](planning::SymbolicNodePosition node) { return planning::fold(nodes, node, planning::LinearAlgebra<C> { {}, this }); };
    auto kept = std::size_t { 0 };
    for (std::size_t i = 0; i < constraints.size(); ++i)
    {
        const auto constraint = constraints[i];
        // left - right comparator 0: a * d + b comparator 0.
        const auto difference = linear_of(constraint.left) - linear_of(constraint.right);
        const auto a = difference.a;
        const auto b = difference.b;
        auto keep = true;
        if (difference.linear)
        {
            if (difference.is_constant() || a == 0)
            {
                if (!formalism::apply(constraint.comparator, b, ygg::float_t { 0 }))
                    return false;
                keep = false;
            }
            else if (constraint.comparator != formalism::BooleanOperatorKind::Ne)
            {
                const auto comparator = a < 0 ? formalism::flipped(constraint.comparator) : constraint.comparator;
                if (!bound_duration(*difference.variable, comparator, -b / a))
                    return false;
                keep = false;
            }
        }
        if (keep)
            constraints[kept++] = constraint;
    }
    constraints.resize(kept);
    return true;
}

template<typename C>
void urd::builder<planning::Timeline, C>::fold_fixed_durations()
{ planning::substitute(nodes, [&](planning::DurationPosition variable) { return fixed_duration(variable); }); }

template<typename C>
void urd::builder<planning::Timeline, C>::settle_pending_total_cost(ygg::float_t& total_cost)
{
    if (!pending_total_cost.has_value())
        return;
    if (const auto fixed = planning::number_of(nodes, *pending_total_cost); fixed.has_value())
    {
        total_cost += *fixed;
        pending_total_cost.reset();
    }
}

template struct urd::builder<planning::Timeline, planning::StateSymbolRepository>;
