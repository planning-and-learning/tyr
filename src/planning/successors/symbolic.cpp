// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/symbolic.hpp"

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/planning/states/storages/temporal_network.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <z3++.h>

namespace tyr::planning
{

namespace
{
/// A duration's value where its bounds fix it: its open action's (equal, not strict), or, once its action ended, the
/// network's between its start and end.
std::optional<ygg::float_t> fixed_duration(const TemporalParts& parts, std::uint32_t variable)
{
    if (variable >= parts.durations.size())
        return std::nullopt;
    const auto& duration = parts.durations[variable];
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

ygg::float_t arithmetic_of(SymbolicKind kind, ygg::float_t left, ygg::float_t right)
{
    switch (kind)
    {
        case SymbolicKind::ADD:
            return left + right;
        case SymbolicKind::SUB:
            return left - right;
        case SymbolicKind::MUL:
            return left * right;
        case SymbolicKind::DIV:
            return left / right;
        case SymbolicKind::CONSTANT:
        case SymbolicKind::DURATION:
            break;
    }
    throw std::logic_error("arithmetic_of: not an operation.");
}

/// The number a node of `nodes` is where every duration it reads is fixed (`fixed(variable)`).
template<typename Fixed>
std::optional<ygg::float_t> number_in(const urd::Store<urd::sequence<SymbolicNode>>& nodes, std::uint32_t index, const Fixed& fixed)
{
    const auto& node = nodes[index];
    if (node.kind == SymbolicKind::CONSTANT)
        return node.value;
    if (node.kind == SymbolicKind::DURATION)
        return fixed(node.left);
    const auto left = number_in(nodes, node.left, fixed);
    if (!left.has_value())
        return std::nullopt;
    const auto right = number_in(nodes, node.right, fixed);
    if (!right.has_value())
        return std::nullopt;
    return arithmetic_of(node.kind, *left, *right);
}

/// The value of a node of `nodes` where each duration has the value `durations` gives it.
ygg::float_t value_in(const urd::Store<urd::sequence<SymbolicNode>>& nodes, std::uint32_t index, std::span<const ygg::float_t> durations)
{
    const auto& node = nodes[index];
    if (node.kind == SymbolicKind::CONSTANT)
        return node.value;
    if (node.kind == SymbolicKind::DURATION)
        return durations[node.left];
    return arithmetic_of(node.kind, value_in(nodes, node.left, durations), value_in(nodes, node.right, durations));
}

/// A comparison with its sides swapped (a < b iff b > a).
formalism::BooleanOperatorKind flipped(formalism::BooleanOperatorKind comparator)
{
    switch (comparator)
    {
        case formalism::BooleanOperatorKind::Le:
            return formalism::BooleanOperatorKind::Ge;
        case formalism::BooleanOperatorKind::Lt:
            return formalism::BooleanOperatorKind::Gt;
        case formalism::BooleanOperatorKind::Ge:
            return formalism::BooleanOperatorKind::Le;
        case formalism::BooleanOperatorKind::Gt:
            return formalism::BooleanOperatorKind::Lt;
        case formalism::BooleanOperatorKind::Eq:
        case formalism::BooleanOperatorKind::Ne:
            return comparator;
    }
    return comparator;
}

/// An expression a * d + b in at most one duration d (none: a = 0).
struct Linear
{
    std::optional<std::uint32_t> variable;
    ygg::float_t a = 0;
    ygg::float_t b = 0;
};

/// The linear form of a node in at most one duration not fixed, none where it is not (nonlinear in it, or several).
std::optional<Linear> linear_of(const TemporalParts& parts, std::uint32_t index)
{
    const auto& node = parts.nodes[index];
    if (node.kind == SymbolicKind::CONSTANT)
        return Linear { std::nullopt, 0, node.value };
    if (node.kind == SymbolicKind::DURATION)
    {
        if (const auto value = fixed_duration(parts, node.left); value.has_value())
            return Linear { std::nullopt, 0, *value };
        return Linear { node.left, 1, 0 };
    }
    const auto left = linear_of(parts, node.left);
    if (!left.has_value())
        return std::nullopt;
    const auto right = linear_of(parts, node.right);
    if (!right.has_value())
        return std::nullopt;
    const auto variable = left->variable.has_value() ? left->variable : right->variable;
    if (left->variable.has_value() && right->variable.has_value() && *left->variable != *right->variable)
        return std::nullopt;
    switch (node.kind)
    {
        case SymbolicKind::ADD:
            return Linear { variable, left->a + right->a, left->b + right->b };
        case SymbolicKind::SUB:
            return Linear { variable, left->a - right->a, left->b - right->b };
        case SymbolicKind::MUL:
            if (!left->variable.has_value())
                return Linear { variable, left->b * right->a, left->b * right->b };
            if (!right->variable.has_value())
                return Linear { variable, left->a * right->b, left->b * right->b };
            return std::nullopt;
        case SymbolicKind::DIV:
            if (right->variable.has_value() || right->b == 0)
                return std::nullopt;
            return Linear { variable, left->a / right->b, left->b / right->b };
        case SymbolicKind::CONSTANT:
        case SymbolicKind::DURATION:
            break;
    }
    return std::nullopt;
}

/// Bounds the duration `variable` by `comparator value` (Le, Lt, Ge, Gt, Eq): its open action's bounds while it runs,
/// the network between its start and end once it ended. False if inconsistent.
bool bound_duration(TemporalParts& parts, std::uint32_t variable, formalism::BooleanOperatorKind comparator, ygg::float_t value)
{
    const auto strict = comparator == formalism::BooleanOperatorKind::Lt || comparator == formalism::BooleanOperatorKind::Gt;
    const auto upper = comparator == formalism::BooleanOperatorKind::Le || comparator == formalism::BooleanOperatorKind::Lt
                       || comparator == formalism::BooleanOperatorKind::Eq;
    const auto lower = comparator == formalism::BooleanOperatorKind::Ge || comparator == formalism::BooleanOperatorKind::Gt
                       || comparator == formalism::BooleanOperatorKind::Eq;
    const auto& duration = parts.durations[variable];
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

formalism::BooleanOperatorKind negated(formalism::BooleanOperatorKind comparator)
{
    switch (comparator)
    {
        case formalism::BooleanOperatorKind::Eq:
            return formalism::BooleanOperatorKind::Ne;
        case formalism::BooleanOperatorKind::Ne:
            return formalism::BooleanOperatorKind::Eq;
        case formalism::BooleanOperatorKind::Lt:
            return formalism::BooleanOperatorKind::Ge;
        case formalism::BooleanOperatorKind::Ge:
            return formalism::BooleanOperatorKind::Lt;
        case formalism::BooleanOperatorKind::Le:
            return formalism::BooleanOperatorKind::Gt;
        case formalism::BooleanOperatorKind::Gt:
            return formalism::BooleanOperatorKind::Le;
    }
    throw std::logic_error("negated: unknown comparator.");
}

std::optional<ygg::float_t> number_of(const TemporalParts& parts, std::uint32_t node)
{
    return number_in(parts.nodes, node, [&](std::uint32_t variable) { return fixed_duration(parts, variable); });
}

/**
 * SymbolicCases
 */

void SymbolicCases::begin(std::span<const std::uint8_t> sides)
{
    m_sides.assign(sides.begin(), sides.end());
    m_decided = 0;
    m_decisions.clear();
    m_decision_nodes.clear();
    m_time_decisions.clear();
}

void SymbolicCases::flatten(const urd::Store<urd::sequence<SymbolicNode>>& nodes,
                            std::uint32_t node,
                            urd::Store<urd::sequence<SymbolicNode>>& out,
                            std::size_t first)
{
    auto copy = nodes[node];
    if (copy.kind != SymbolicKind::CONSTANT && copy.kind != SymbolicKind::DURATION)
    {
        flatten(nodes, copy.left, out, first);
        copy.left = static_cast<std::uint32_t>(out.size() - 1 - first);
        flatten(nodes, copy.right, out, first);
        copy.right = static_cast<std::uint32_t>(out.size() - 1 - first);
    }
    out.push_back(copy);
}

bool SymbolicCases::decide(std::uint32_t i, std::uint32_t j, ygg::float_t bound, bool strict)
{
    for (const auto& decision : m_time_decisions)
        if (decision.i == i && decision.j == j && decision.bound == bound && decision.strict == strict)
            return decision.holds;
    const auto holds = m_decided < m_sides.size() && m_sides[m_decided] != 0;
    ++m_decided;
    m_time_decisions.push_back(TimeDecision { i, j, bound, strict, holds });
    return holds;
}

bool SymbolicCases::decide(formalism::BooleanOperatorKind comparator,
                           const urd::Store<urd::sequence<SymbolicNode>>& nodes,
                           std::uint32_t left,
                           std::uint32_t right)
{
    m_scratch.clear();
    flatten(nodes, left, m_scratch, 0);
    const auto middle = m_scratch.size();
    flatten(nodes, right, m_scratch, middle);
    const auto scratch = std::span<const SymbolicNode>(m_scratch);
    const auto decided = std::span<const SymbolicNode>(m_decision_nodes);
    for (const auto& decision : m_decisions)
    {
        if (decision.comparator == comparator && decision.middle - decision.first == middle
            && std::ranges::equal(decided.subspan(decision.first, decision.last - decision.first), scratch))
            return decision.holds;
    }
    const auto holds = m_decided < m_sides.size() && m_sides[m_decided] != 0;
    ++m_decided;
    const auto first = m_decision_nodes.size();
    for (const auto& node : m_scratch)
        m_decision_nodes.push_back(node);
    m_decisions.push_back(Decision { comparator, first, first + middle, m_decision_nodes.size(), holds });
    return holds;
}

/**
 * SymbolicExpression
 */

SymbolicExpression SymbolicExpression::of(const urd::Store<urd::sequence<SymbolicNode>>& pool, std::uint32_t node)
{
    auto expression = SymbolicExpression {};
    // Each operand before its operation, named by its position (SymbolicCases::flatten from 0).
    const auto copy = [&](const auto& self, std::uint32_t index) -> std::uint32_t
    {
        auto each = pool[index];
        if (each.kind != SymbolicKind::CONSTANT && each.kind != SymbolicKind::DURATION)
        {
            each.left = self(self, each.left);
            each.right = self(self, each.right);
        }
        expression.nodes.push_back(each);
        return static_cast<std::uint32_t>(expression.nodes.size() - 1);
    };
    expression.root = copy(copy, node);
    return expression;
}

SymbolicExpression SymbolicExpression::constant(ygg::float_t value)
{
    auto expression = SymbolicExpression {};
    expression.nodes.push_back(SymbolicNode { SymbolicKind::CONSTANT, 0, 0, value });
    return expression;
}

std::optional<ygg::float_t> SymbolicExpression::number() const
{
    return number_in(nodes, root, [](std::uint32_t /*variable*/) { return std::optional<ygg::float_t> {}; });
}

std::string SymbolicExpression::str() const
{
    const auto write = [&](const auto& self, std::uint32_t index) -> std::string
    {
        const auto& node = nodes[index];
        switch (node.kind)
        {
            case SymbolicKind::CONSTANT:
                return fmt::format("{}", node.value);
            case SymbolicKind::DURATION:
                return fmt::format("?d{}", node.left);
            case SymbolicKind::ADD:
                return fmt::format("(+ {} {})", self(self, node.left), self(self, node.right));
            case SymbolicKind::SUB:
                return fmt::format("(- {} {})", self(self, node.left), self(self, node.right));
            case SymbolicKind::MUL:
                return fmt::format("(* {} {})", self(self, node.left), self(self, node.right));
            case SymbolicKind::DIV:
                return fmt::format("(/ {} {})", self(self, node.left), self(self, node.right));
        }
        return "";
    };
    return write(write, root);
}

/**
 * SymbolicScope
 */

void SymbolicScope::begin(const TemporalParts& parts, SymbolicMode mode)
{
    m_parts = &parts;
    m_mode = mode;
    m_duration.reset();
    m_fixed.reset();
    m_nodes.clear();
    for (const auto& node : parts.nodes)
        m_nodes.push_back(node);
    m_written.clear();
    m_constraints.clear();
    m_auxiliary.clear();
}

void SymbolicScope::set_duration(std::uint32_t variable, std::optional<ygg::float_t> fixed)
{
    m_duration = variable;
    m_fixed = fixed;
}

std::optional<ygg::float_t> SymbolicScope::fixed_duration(std::uint32_t variable) const
{
    if (m_duration.has_value() && *m_duration == variable && m_fixed.has_value())
        return m_fixed;
    return planning::fixed_duration(*m_parts, variable);
}

std::optional<ygg::float_t> SymbolicScope::number_of(std::uint32_t node) const
{
    return number_in(m_nodes, node, [&](std::uint32_t variable) { return fixed_duration(variable); });
}

std::uint32_t SymbolicScope::push(SymbolicNode node)
{
    m_nodes.push_back(node);
    return static_cast<std::uint32_t>(m_nodes.size() - 1);
}

std::uint32_t SymbolicScope::node_of(SymbolicTerm term)
{
    if (!term.constant)
        return term.node;
    return push(SymbolicNode { SymbolicKind::CONSTANT, 0, 0, term.value });
}

SymbolicTerm SymbolicScope::duration()
{
    if (!m_duration.has_value())
        throw std::logic_error("?duration outside a durative action.");
    if (const auto value = fixed_duration(*m_duration); value.has_value())
        return SymbolicTerm { true, *value, 0 };
    return SymbolicTerm { false, 0, push(SymbolicNode { SymbolicKind::DURATION, *m_duration, 0, 0 }) };
}

SymbolicTerm SymbolicScope::fluent(std::uint32_t fterm, ygg::float_t number)
{
    const auto value = std::ranges::find_if(m_parts->values, [&](const SymbolicValue& each) { return each.fterm == fterm; });
    if (value == m_parts->values.end())
        return SymbolicTerm { true, number, 0 };
    if (const auto fixed = number_of(value->node); fixed.has_value())
        return SymbolicTerm { true, *fixed, 0 };
    return SymbolicTerm { false, 0, value->node };
}

SymbolicTerm SymbolicScope::combine(SymbolicKind kind, SymbolicTerm left, SymbolicTerm right)
{
    if (left.constant && right.constant)
        return SymbolicTerm { true, arithmetic_of(kind, left.value, right.value), 0 };
    // x + 0, 0 + x, x - 0: x.
    if (kind == SymbolicKind::ADD && left.constant && left.value == 0)
        return right;
    if ((kind == SymbolicKind::ADD || kind == SymbolicKind::SUB) && right.constant && right.value == 0)
        return left;
    const auto left_node = node_of(left);
    const auto right_node = node_of(right);
    return SymbolicTerm { false, 0, push(SymbolicNode { kind, left_node, right_node, 0 }) };
}

SymbolicTerm SymbolicScope::arithmetic(formalism::ArithmeticOperatorKind operation, SymbolicTerm left, SymbolicTerm right)
{
    switch (operation)
    {
        case formalism::ArithmeticOperatorKind::Add:
            return combine(SymbolicKind::ADD, left, right);
        case formalism::ArithmeticOperatorKind::Sub:
            return combine(SymbolicKind::SUB, left, right);
        case formalism::ArithmeticOperatorKind::Mul:
            return combine(SymbolicKind::MUL, left, right);
        case formalism::ArithmeticOperatorKind::Div:
            return combine(SymbolicKind::DIV, left, right);
    }
    throw std::logic_error("SymbolicScope::arithmetic: unknown operation.");
}

SymbolicTerm SymbolicScope::apply(formalism::NumericEffectOperatorKind operation, SymbolicTerm current, SymbolicTerm operand)
{
    switch (operation)
    {
        case formalism::NumericEffectOperatorKind::Assign:
            return operand;
        case formalism::NumericEffectOperatorKind::Increase:
            return combine(SymbolicKind::ADD, current, operand);
        case formalism::NumericEffectOperatorKind::Decrease:
            return combine(SymbolicKind::SUB, current, operand);
        case formalism::NumericEffectOperatorKind::ScaleUp:
            return combine(SymbolicKind::MUL, current, operand);
        case formalism::NumericEffectOperatorKind::ScaleDown:
            return combine(SymbolicKind::DIV, current, operand);
    }
    throw std::logic_error("SymbolicScope::apply: unknown operation.");
}

bool SymbolicScope::commit(formalism::BooleanOperatorKind comparator, SymbolicTerm left, SymbolicTerm right)
{
    if (left.constant && right.constant)
        return formalism::apply(comparator, left.value, right.value);
    // A comparison with an undefined value (no number) does not hold, whatever the schedule.
    if ((left.constant && std::isnan(left.value)) || (right.constant && std::isnan(right.value)))
        return false;
    const auto left_node = node_of(left);
    const auto right_node = node_of(right);
    m_constraints.push_back(SymbolicConstraint { comparator, left_node, right_node });
    return true;
}

bool SymbolicScope::holds(formalism::BooleanOperatorKind comparator, SymbolicTerm left, SymbolicTerm right)
{
    if (left.constant && right.constant)
        return formalism::apply(comparator, left.value, right.value);
    if ((left.constant && std::isnan(left.value)) || (right.constant && std::isnan(right.value)))
        return false;
    switch (m_mode)
    {
        case SymbolicMode::COMMIT:
            return commit(comparator, left, right);
        case SymbolicMode::ASSUME:
            return true;
        case SymbolicMode::SPLIT:
        {
            if (m_cases == nullptr)
                throw std::logic_error("SymbolicScope: a split without cases (set_cases).");
            const auto left_node = node_of(left);
            const auto right_node = node_of(right);
            const auto holds = m_cases->decide(comparator, m_nodes, left_node, right_node);
            m_constraints.push_back(SymbolicConstraint { holds ? comparator : negated(comparator), left_node, right_node });
            return holds;
        }
    }
    return false;
}

SymbolicTerm SymbolicScope::current(std::uint32_t fterm, ygg::float_t number)
{
    const auto written = std::ranges::find_if(m_written, [&](const SymbolicValue& value) { return value.fterm == fterm; });
    if (written == m_written.end())
        return fluent(fterm, number);
    if (written->node == written_number)
        return SymbolicTerm { true, number, 0 };
    return SymbolicTerm { false, 0, written->node };
}

std::optional<ygg::float_t> SymbolicScope::write(std::uint32_t fterm, SymbolicTerm value)
{
    const auto removed = std::ranges::remove_if(m_written, [&](const SymbolicValue& each) { return each.fterm == fterm; });
    m_written.erase(removed.begin(), removed.end());
    if (value.constant)
    {
        m_written.push_back(SymbolicValue { fterm, written_number });
        return value.value;
    }
    m_written.push_back(SymbolicValue { fterm, value.node });
    return std::nullopt;
}

SymbolicTerm SymbolicScope::auxiliary(std::uint32_t fterm, ygg::float_t number)
{
    auto rest = std::optional<std::uint32_t> {};
    const auto written = std::ranges::find(m_auxiliary, fterm, &SymbolicValue::fterm);
    if (written != m_auxiliary.end())
    {
        if (written->node != written_number)
            rest = written->node;
    }
    else
    {
        const auto parent = std::ranges::find(m_parts->auxiliary_values, fterm, &SymbolicValue::fterm);
        if (parent != m_parts->auxiliary_values.end())
            rest = parent->node;
    }
    if (!rest.has_value())
        return SymbolicTerm { true, number, 0 };
    if (const auto fixed = number_of(*rest); fixed.has_value())
        return SymbolicTerm { true, number + *fixed, 0 };
    return combine(SymbolicKind::ADD, SymbolicTerm { true, number, 0 }, SymbolicTerm { false, 0, *rest });
}

void SymbolicScope::accumulate(std::uint32_t fterm, formalism::NumericEffectOperatorKind operation, ygg::float_t& number, SymbolicTerm operand)
{
    const auto write_rest = [&](std::uint32_t node)
    {
        const auto removed = std::ranges::remove_if(m_auxiliary, [&](const SymbolicValue& each) { return each.fterm == fterm; });
        m_auxiliary.erase(removed.begin(), removed.end());
        m_auxiliary.push_back(SymbolicValue { fterm, node });
    };
    const auto additive = operation == formalism::NumericEffectOperatorKind::Increase || operation == formalism::NumericEffectOperatorKind::Decrease;
    if (additive && operand.constant)
    {
        number = formalism::apply(operation, number, operand.value);
        return;
    }
    const auto whole = auxiliary(fterm, 0);
    if (additive)
    {
        // The rest so far (0 where there is none) and the increment.
        const auto rest = combine(operation == formalism::NumericEffectOperatorKind::Increase ? SymbolicKind::ADD : SymbolicKind::SUB, whole, operand);
        write_rest(rest.constant ? written_number : rest.node);
        if (rest.constant)
            number += rest.value;
        return;
    }
    const auto result = apply(operation, combine(SymbolicKind::ADD, SymbolicTerm { true, number, 0 }, whole), operand);
    if (result.constant)
    {
        number = result.value;
        write_rest(written_number);
        return;
    }
    number = 0;
    write_rest(result.node);
}

void SymbolicScope::rewind(const Mark& mark)
{
    m_nodes.resize(mark.nodes);
    m_written.resize(mark.written);
    m_constraints.resize(mark.constraints);
    m_auxiliary.resize(mark.auxiliary);
}

void SymbolicScope::write_into(TemporalParts& parts) const
{
    parts.nodes.clear();
    for (const auto& node : m_nodes)
        parts.nodes.push_back(node);
    for (const auto& written : m_written)
    {
        const auto removed = std::ranges::remove_if(parts.values, [&](const SymbolicValue& value) { return value.fterm == written.fterm; });
        parts.values.erase(removed.begin(), removed.end());
        if (written.node != written_number)
            parts.values.push_back(written);
    }
    std::ranges::sort(parts.values, {}, &SymbolicValue::fterm);
    for (const auto& written : m_auxiliary)
    {
        const auto removed = std::ranges::remove_if(parts.auxiliary_values, [&](const SymbolicValue& value) { return value.fterm == written.fterm; });
        parts.auxiliary_values.erase(removed.begin(), removed.end());
        if (written.node != written_number)
            parts.auxiliary_values.push_back(written);
    }
    std::ranges::sort(parts.auxiliary_values, {}, &SymbolicValue::fterm);
    for (const auto& constraint : m_constraints)
        parts.constraints.push_back(constraint);
}

/**
 * fold_symbolic_constraints
 */

bool fold_symbolic_constraints(TemporalParts& parts)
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
                const auto comparator = a < 0 ? flipped(constraint.comparator) : constraint.comparator;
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

void settle_auxiliary_values(TemporalParts& parts, ygg::float_t& total_cost)
{
    auto kept = std::size_t { 0 };
    for (std::size_t i = 0; i < parts.auxiliary_values.size(); ++i)
    {
        const auto value = parts.auxiliary_values[i];
        if (const auto fixed = number_of(parts, value.node); fixed.has_value())
            total_cost += *fixed;
        else
            parts.auxiliary_values[kept++] = value;
    }
    parts.auxiliary_values.resize(kept);
}

namespace
{
/// A value within a bound's interval [lower, upper] (strict ends inside it): its point where it is one, its middle where
/// it is bounded, one past its lower end otherwise.
ygg::float_t within(TemporalBound lower, TemporalBound upper)
{
    if (upper.value == TemporalNetwork::infinity)
        return lower.value + 1;
    if (!lower.strict && !upper.strict && lower.value == upper.value)
        return lower.value;
    return (lower.value + upper.value) / 2;
}
}

std::optional<std::vector<ygg::float_t>> symbolic_witness(const TemporalParts& parts, SymbolicSolver& solver)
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
                const auto open = std::ranges::find(parts.open, static_cast<std::uint32_t>(k), &OpenAction::duration);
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
        auto model = solver.schedule(parts);
        if (!model.has_value())
            return std::nullopt;
        durations = std::move(model->durations);
    }
    auto values = std::vector<ygg::float_t>();
    for (const auto& value : parts.values)
    {
        values.push_back(value_in(parts.nodes, value.node, durations));
    }
    return values;
}

/**
 * ScheduleRecorder
 */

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

std::uint32_t ScheduleRecorder::copy_node(const TemporalParts& parts, std::uint32_t node, std::vector<std::uint32_t>& copied)
{
    if (copied[node] != written_number)
        return copied[node];
    auto copy = parts.nodes[node];
    if (copy.kind == SymbolicKind::DURATION)
        copy.left = duration_of(m_global.at(parts.durations[copy.left].start));
    else if (copy.kind != SymbolicKind::CONSTANT)
    {
        copy.left = copy_node(parts, copy.left, copied);
        copy.right = copy_node(parts, copy.right, copied);
    }
    m_parts.nodes.push_back(copy);
    copied[node] = static_cast<std::uint32_t>(m_parts.nodes.size() - 1);
    return copied[node];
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
    auto copied = std::vector<std::uint32_t>(parts.nodes.size(), written_number);
    for (const auto& constraint : parts.constraints)
    {
        const auto left = copy_node(parts, constraint.left, copied);
        const auto right = copy_node(parts, constraint.right, copied);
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
    auto copied = std::vector<std::uint32_t>(parts.nodes.size(), written_number);
    return copy_node(parts, node, copied);
}

std::uint32_t ScheduleRecorder::constant(ygg::float_t value)
{
    m_parts.nodes.push_back(SymbolicNode { SymbolicKind::CONSTANT, 0, 0, value });
    return static_cast<std::uint32_t>(m_parts.nodes.size() - 1);
}

ygg::float_t ScheduleRecorder::value_at(const Schedule& schedule, std::uint32_t node) const { return value_in(m_parts.nodes, node, schedule.variables); }

ScheduleRecorder::Schedule ScheduleRecorder::solve(SymbolicSolver& solver, std::optional<Objective> objective) const
{
    if (!m_consistent)
        throw std::invalid_argument("schedule: no schedule meets the plan's temporal constraints.");
    auto schedule = Schedule {};
    if (m_parts.constraints.empty() && !objective.has_value())
    {
        // The network's earliest times (with the open durations' bounds as its own: their ends are none of its
        // timepoints) are a schedule; an open duration its lower bound.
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
    }
    else
    {
        auto model = objective.has_value() ? solver.optimize(m_parts, objective->node, objective->minimize) : solver.schedule(m_parts);
        if (!model.has_value())
            throw std::invalid_argument("schedule: no schedule meets the plan's constraints over durations.");
        schedule.times = std::move(model->times);
        schedule.variables = std::move(model->durations);
        schedule.optimal = model->optimal;
    }
    // Every bound the happenings recorded holds at these times (as the network decides a bound: its tolerance).
    const auto& network = m_parts.network;
    for (std::size_t i = 0; i < network.size(); ++i)
        for (std::size_t j = 0; j < network.size(); ++j)
        {
            const auto bound = network.distance(i, j);
            if (i == j || bound.value == TemporalNetwork::infinity)
                continue;
            const auto difference = schedule.times[j] - schedule.times[i];
            const auto slack = ygg::FloatTolerance<ygg::float_t>::tolerance(bound.value, 0);
            if (bound.strict ? !(difference < bound.value + slack) : !(difference <= bound.value + slack))
                throw std::invalid_argument("schedule: the schedule found violates a bound of the plan's temporal network.");
        }
    schedule.durations.assign(schedule.times.size(), std::numeric_limits<ygg::float_t>::quiet_NaN());
    for (const auto& duration : m_parts.durations)
        if (duration.end != open_end)
            schedule.durations[duration.start] = schedule.times[duration.end] - schedule.times[duration.start];
    return schedule;
}

/**
 * SymbolicSolver
 */

namespace
{
/// The base of the decimal digits a number is written in for Z3 (its exact rational).
constexpr auto decimal_base = 10;
}

struct SymbolicSolver::Impl
{
    z3::context context;
    z3::solver solver;
    std::chrono::milliseconds timeout { default_solver_timeout };
    std::size_t checks = 0;
    std::chrono::nanoseconds time { 0 };

    Impl() : solver(context) {}

    /// A number as Z3's exact rational (a double is m * 2^e).
    z3::expr number(ygg::float_t value)
    {
        if (!std::isfinite(value))
            throw std::invalid_argument("SymbolicSolver: a constraint with a number that is not finite.");
        auto exponent = 0;
        const auto fraction = std::frexp(static_cast<double>(value), &exponent);
        // The significand as an integer: the fraction scaled by its bits.
        constexpr auto significand_bits = std::numeric_limits<double>::digits;
        const auto mantissa = static_cast<std::int64_t>(std::ldexp(fraction, significand_bits));
        exponent -= significand_bits;
        auto power = std::string("1");
        for (auto i = 0; i < std::abs(exponent); ++i)
        {
            // power *= 2, in decimal.
            auto carry = 0;
            for (auto digit = power.rbegin(); digit != power.rend(); ++digit)
            {
                const auto doubled = ((*digit - '0') * 2) + carry;
                *digit = static_cast<char>('0' + (doubled % decimal_base));
                carry = doubled / decimal_base;
            }
            if (carry != 0)
                power.insert(power.begin(), static_cast<char>('0' + carry));
        }
        const auto numerator = std::to_string(mantissa);
        if (exponent >= 0)
            return context.real_val(numerator.c_str()) * context.real_val(power.c_str());
        return context.real_val(fmt::format("{}/{}", numerator, power).c_str());
    }

    /// Z3's |x|, and the larger of two.
    static z3::expr absolute(const z3::expr& x) { return z3::ite(x >= 0, x, -x); }

    static z3::expr larger(const z3::expr& a, const z3::expr& b) { return z3::ite(a >= b, a, b); }

    /// tyr's tolerance of a comparison of a and b (ygg::FloatTolerance: the larger of its absolute epsilon and its
    /// relative one times the larger magnitude), so that the solver and tyr's comparisons (FloatCmp) agree at a bound.
    z3::expr tolerance(const z3::expr& a, const z3::expr& b)
    {
        using Tolerance = ygg::FloatTolerance<ygg::float_t>;
        return larger(number(Tolerance::abs_epsilon), number(Tolerance::rel_epsilon) * larger(absolute(a), absolute(b)));
    }

    /// A comparison as tyr decides it (formalism::FloatCmp): equal within the tolerance, a non-strict bound relaxed by
    /// it, a strict one tightened by it. Exact (no tolerance) where `tolerant` is false.
    z3::expr compare(formalism::BooleanOperatorKind comparator, const z3::expr& left, const z3::expr& right, bool tolerant)
    {
        const auto slack = tolerant ? tolerance(left, right) : context.real_val(0);
        switch (comparator)
        {
            case formalism::BooleanOperatorKind::Eq:
                return absolute(left - right) <= slack;
            case formalism::BooleanOperatorKind::Ne:
                return absolute(left - right) > slack;
            case formalism::BooleanOperatorKind::Le:
                return left <= right + slack;
            case formalism::BooleanOperatorKind::Lt:
                return left < right - slack;
            case formalism::BooleanOperatorKind::Ge:
                return left + slack >= right;
            case formalism::BooleanOperatorKind::Gt:
                return left > right + slack;
        }
        throw std::logic_error("SymbolicSolver: unknown comparator.");
    }

    /// A bound of the network, as the network decides it (TemporalNetwork: its tolerance at the bound's value; none where
    /// `tolerant` is false).
    z3::expr bound(const z3::expr& difference, TemporalBound value, bool tolerant)
    {
        const auto slack = tolerant ? number(ygg::FloatTolerance<ygg::float_t>::tolerance(value.value, 0)) : context.real_val(0);
        return value.strict ? difference < number(value.value) - slack : difference <= number(value.value) + slack;
    }

    /// The variables of a check: each timepoint's time, each duration variable's value (an ended one's: its end's time
    /// minus its start's), and each node's expression.
    struct Variables
    {
        std::vector<z3::expr> timepoints;
        std::vector<z3::expr> durations;
        std::vector<z3::expr> nodes;
    };

    /// Adds what `parts` requires (satisfiable) to `sink` (a solver, or an optimize), as tyr decides it where `tolerant`.
    template<typename Sink>
    Variables assert_parts(const TemporalParts& parts, Sink& sink, bool tolerant)
    {
        auto variables = Variables {};
        const auto& network = parts.network;
        for (std::size_t i = 0; i < network.size(); ++i)
            variables.timepoints.push_back(context.real_const(fmt::format("t{}", i).c_str()));
        sink.add(variables.timepoints.front() == context.real_val(0));
        for (std::size_t i = 0; i < network.size(); ++i)
            for (std::size_t j = 0; j < network.size(); ++j)
            {
                const auto value = network.distance(i, j);
                if (i == j || value.value == TemporalNetwork::infinity)
                    continue;
                sink.add(bound(variables.timepoints[j] - variables.timepoints[i], value, tolerant));
            }

        for (std::size_t k = 0; k < parts.durations.size(); ++k)
        {
            const auto& duration = parts.durations[k];
            if (duration.end != open_end)
            {
                variables.durations.push_back(variables.timepoints[duration.end] - variables.timepoints[duration.start]);
                continue;
            }
            auto variable = context.real_const(fmt::format("d{}", k).c_str());
            sink.add(variable >= context.real_val(0));
            for (const auto& open : parts.open)
                if (open.duration == k)
                {
                    sink.add(bound(-variable, TemporalBound { -open.min_duration.value, open.min_duration.strict }, tolerant));
                    if (open.max_duration.value != TemporalNetwork::infinity)
                        sink.add(bound(variable, open.max_duration, tolerant));
                }
            variables.durations.push_back(variable);
        }

        auto& nodes = variables.nodes;
        for (const auto& node : parts.nodes)
        {
            switch (node.kind)
            {
                case SymbolicKind::CONSTANT:
                    nodes.push_back(number(node.value));
                    break;
                case SymbolicKind::DURATION:
                    nodes.push_back(variables.durations[node.left]);
                    break;
                case SymbolicKind::ADD:
                    nodes.push_back(nodes[node.left] + nodes[node.right]);
                    break;
                case SymbolicKind::SUB:
                    nodes.push_back(nodes[node.left] - nodes[node.right]);
                    break;
                case SymbolicKind::MUL:
                    nodes.push_back(nodes[node.left] * nodes[node.right]);
                    break;
                case SymbolicKind::DIV:
                    // PDDL: a division by zero is undefined, so no schedule divides by zero.
                    sink.add(nodes[node.right] != context.real_val(0));
                    nodes.push_back(nodes[node.left] / nodes[node.right]);
                    break;
            }
        }
        for (const auto& constraint : parts.constraints)
            sink.add(compare(constraint.comparator, nodes[constraint.left], nodes[constraint.right], tolerant));
        return variables;
    }

    /// The solver, reset, its timeout set.
    z3::solver& fresh_solver()
    {
        solver.reset();
        auto parameters = z3::params(context);
        parameters.set("timeout", static_cast<unsigned>(timeout.count()));
        solver.set(parameters);
        return solver;
    }

    /// The answer of `result`: whether some schedule meets what is asserted; SolverUnknown without one (`reason`).
    bool answer(z3::check_result result, std::chrono::steady_clock::time_point begin, const std::string& reason)
    {
        ++checks;
        time += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin);
        if (result == z3::sat)
            return true;
        if (result == z3::unsat)
            return false;
        throw SolverUnknown(fmt::format("SymbolicSolver: no answer whether a schedule meets the constraints over durations ({}; timeout {} ms: "
                                        "SymbolicSolver::set_timeout).",
                                        reason,
                                        timeout.count()));
    }

    /// A model's value of `expression` as a number (a rational, or an algebraic number: a root of a nonlinear
    /// constraint, by its decimal expansion).
    [[nodiscard]] ygg::float_t value_of(const z3::model& model, const z3::expr& expression) const
    {
        const auto value = model.eval(expression, true);
        // As many decimal digits as a double round-trips through.
        auto text = std::string(Z3_get_numeral_decimal_string(context, value, std::numeric_limits<double>::max_digits10));
        if (!text.empty() && text.back() == '?')
            text.pop_back();
        return static_cast<ygg::float_t>(std::stod(text));
    }

    [[nodiscard]] SymbolicSolver::Model model_of(const z3::model& model, const Variables& variables, bool optimal) const
    {
        auto result = SymbolicSolver::Model {};
        for (const auto& timepoint : variables.timepoints)
            result.times.push_back(value_of(model, timepoint));
        for (const auto& duration : variables.durations)
            result.durations.push_back(value_of(model, duration));
        result.optimal = optimal;
        return result;
    }

    bool satisfiable(const TemporalParts& parts)
    {
        const auto begin = std::chrono::steady_clock::now();
        auto& sink = fresh_solver();
        static_cast<void>(assert_parts(parts, sink, true));
        const auto result = sink.check();
        return answer(result, begin, result == z3::unknown ? sink.reason_unknown() : std::string());
    }

    std::optional<SymbolicSolver::Model> schedule(const TemporalParts& parts)
    {
        const auto begin = std::chrono::steady_clock::now();
        auto& sink = fresh_solver();
        const auto variables = assert_parts(parts, sink, true);
        const auto result = sink.check();
        if (!answer(result, begin, result == z3::unknown ? sink.reason_unknown() : std::string()))
            return std::nullopt;
        return model_of(sink.get_model(), variables, true);
    }

    /// Whether every constraint of `parts` and its node `objective` are linear in the durations: no product of two
    /// expressions that read durations, no division by one.
    static bool linear(const TemporalParts& parts, std::uint32_t objective)
    {
        auto reads = std::vector<bool>(parts.nodes.size(), false);
        auto linear_nodes = std::vector<bool>(parts.nodes.size(), true);
        for (std::size_t i = 0; i < parts.nodes.size(); ++i)
        {
            const auto& node = parts.nodes[i];
            if (node.kind == SymbolicKind::DURATION)
                reads[i] = true;
            else if (node.kind != SymbolicKind::CONSTANT)
            {
                reads[i] = reads[node.left] || reads[node.right];
                linear_nodes[i] = linear_nodes[node.left] && linear_nodes[node.right];
                if ((node.kind == SymbolicKind::MUL && reads[node.left] && reads[node.right]) || (node.kind == SymbolicKind::DIV && reads[node.right]))
                    linear_nodes[i] = false;
            }
        }
        return linear_nodes.at(objective)
               && std::ranges::all_of(parts.constraints,
                                      [&](const SymbolicConstraint& constraint) { return linear_nodes[constraint.left] && linear_nodes[constraint.right]; });
    }

    std::optional<SymbolicSolver::Model> optimize(const TemporalParts& parts, std::uint32_t objective, bool minimize)
    {
        if (!linear(parts, objective))
        {
            auto model = schedule(parts);
            if (model.has_value())
                model->optimal = false;
            return model;
        }
        // Exactly, without the tolerance (which an optimum would use up): where only the tolerance admits a schedule, one
        // meeting the plan as tyr decides it, not proven optimal.
        const auto begin = std::chrono::steady_clock::now();
        auto optimizer = z3::optimize(context);
        auto parameters = z3::params(context);
        parameters.set("timeout", static_cast<unsigned>(timeout.count()));
        optimizer.set(parameters);
        const auto variables = assert_parts(parts, optimizer, false);
        const auto goal = minimize ? optimizer.minimize(variables.nodes.at(objective)) : optimizer.maximize(variables.nodes.at(objective));
        const auto result = optimizer.check();
        if (result == z3::unsat)
        {
            ++checks;
            time += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin);
            auto model = schedule(parts);
            if (model.has_value())
                model->optimal = false;
            return model;
        }
        static_cast<void>(answer(result, begin, result == z3::unknown ? std::string(Z3_optimize_get_reason_unknown(context, optimizer)) : std::string()));
        // Its optimum is attained where its bound is a number (not unbounded, no infinitesimal: a strict bound's infimum).
        const auto optimum = minimize ? optimizer.lower(goal) : optimizer.upper(goal);
        return model_of(optimizer.get_model(), variables, optimum.is_numeral());
    }
};

// The context is made on the first check: a generator of a task whose values are all numbers never makes one.
SymbolicSolver::SymbolicSolver() = default;

SymbolicSolver::Impl& SymbolicSolver::impl()
{
    if (!m_impl)
        m_impl = std::make_unique<Impl>();
    return *m_impl;
}

SymbolicSolver::~SymbolicSolver() = default;

SymbolicSolver::SymbolicSolver(SymbolicSolver&&) noexcept = default;

SymbolicSolver& SymbolicSolver::operator=(SymbolicSolver&&) noexcept = default;

std::chrono::milliseconds SymbolicSolver::timeout() const noexcept { return m_timeout; }

void SymbolicSolver::set_timeout(std::chrono::milliseconds timeout) noexcept { m_timeout = timeout; }

bool SymbolicSolver::satisfiable(const TemporalParts& parts)
{
    auto& solver = impl();
    solver.timeout = m_timeout;
    return solver.satisfiable(parts);
}

std::optional<SymbolicSolver::Model> SymbolicSolver::schedule(const TemporalParts& parts)
{
    auto& solver = impl();
    solver.timeout = m_timeout;
    return solver.schedule(parts);
}

std::optional<SymbolicSolver::Model> SymbolicSolver::optimize(const TemporalParts& parts, std::uint32_t objective, bool minimize)
{
    auto& solver = impl();
    solver.timeout = m_timeout;
    return solver.optimize(parts, objective, minimize);
}

std::size_t SymbolicSolver::checks() const noexcept { return m_impl ? m_impl->checks : 0; }

std::chrono::nanoseconds SymbolicSolver::check_time() const noexcept { return m_impl ? m_impl->time : std::chrono::nanoseconds { 0 }; }

}
