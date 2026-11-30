// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/symbolic_scope.hpp"

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "symbolic_nodes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

namespace
{
/// An expression as PDDL writes it: (op left right), ?d<k> the duration at position k.
struct TextAlgebra
{
    using Value = std::string;

    Value number(ygg::float_t value) const { return fmt::format("{}", value); }

    Value duration(DurationPosition position) const { return fmt::format("?d{}", position); }

    Value operation(formalism::ArithmeticOperatorKind operation, const Value& left, const Value& right) const
    {
        constexpr auto symbols = std::array { "+", "-", "*", "/" };
        return fmt::format("({} {} {})", symbols.at(static_cast<std::size_t>(operation)), left, right);
    }
};
}

SymbolicExpression SymbolicExpression::of(const SymbolicNodes& pool, SymbolicNodePosition node)
{
    auto expression = SymbolicExpression {};
    auto copied = std::vector<SymbolicNodePosition>(pool.size(), unassigned_node);
    expression.root = copy_expression(pool, node, expression.nodes, 0, copied, [](DurationPosition position) { return position; });
    return expression;
}

SymbolicExpression SymbolicExpression::constant(ygg::float_t value)
{
    auto expression = SymbolicExpression {};
    expression.nodes.push_back(SymbolicNumber { value });
    return expression;
}

std::optional<ygg::float_t> SymbolicExpression::number() const
{
    return number_in(nodes, root, [](DurationPosition /*variable*/) { return std::optional<ygg::float_t> {}; });
}

std::string SymbolicExpression::str() const { return fold(nodes, root, TextAlgebra {}); }

void SymbolicScope::begin(const TimelineBuilder& parts, SymbolicMode mode)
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
    m_total_cost.clear();
}

void SymbolicScope::set_duration(DurationPosition variable, std::optional<ygg::float_t> fixed)
{
    m_duration = variable;
    m_fixed = fixed;
}

std::optional<ygg::float_t> SymbolicScope::fixed_duration(DurationPosition variable) const
{
    if (m_duration.has_value() && *m_duration == variable && m_fixed.has_value())
        return m_fixed;
    return planning::fixed_duration(*m_parts, variable);
}

std::optional<ygg::float_t> SymbolicScope::number_of(SymbolicNodePosition node) const
{
    return number_in(m_nodes, node, [&](DurationPosition variable) { return fixed_duration(variable); });
}

SymbolicNodePosition SymbolicScope::push(SymbolicNode node)
{
    m_nodes.push_back(node);
    return SymbolicNodePosition(static_cast<SymbolicNodePosition::value_type>(m_nodes.size() - 1));
}

SymbolicNodePosition SymbolicScope::node_of(SymbolicTerm term)
{
    if (!term.constant)
        return term.node;
    return push(SymbolicNumber { term.value });
}

SymbolicTerm SymbolicScope::duration()
{
    if (!m_duration.has_value())
        throw std::logic_error("?duration outside a durative action.");
    if (const auto value = fixed_duration(*m_duration); value.has_value())
        return SymbolicTerm { true, *value, SymbolicNodePosition() };
    return SymbolicTerm { false, 0, push(SymbolicDuration { *m_duration }) };
}

SymbolicTerm SymbolicScope::fluent(std::uint32_t fterm, ygg::float_t number)
{
    const auto value = std::ranges::find_if(m_parts->values, [&](const SymbolicValue& each) { return each.fterm == fterm; });
    if (value == m_parts->values.end())
        return SymbolicTerm { true, number, SymbolicNodePosition() };
    if (const auto fixed = number_of(value->node); fixed.has_value())
        return SymbolicTerm { true, *fixed, SymbolicNodePosition() };
    return SymbolicTerm { false, 0, value->node };
}

SymbolicTerm SymbolicScope::arithmetic(formalism::ArithmeticOperatorKind operation, SymbolicTerm left, SymbolicTerm right)
{
    using enum formalism::ArithmeticOperatorKind;
    if (left.constant && right.constant)
        return SymbolicTerm { true, formalism::apply(operation, left.value, right.value), SymbolicNodePosition() };
    // x + 0, 0 + x, x - 0: x.
    if (operation == Add && left.constant && left.value == 0)
        return right;
    if ((operation == Add || operation == Sub) && right.constant && right.value == 0)
        return left;
    const auto left_node = node_of(left);
    const auto right_node = node_of(right);
    return SymbolicTerm { false, 0, push(SymbolicOperation { operation, left_node, right_node }) };
}

SymbolicTerm SymbolicScope::apply(formalism::NumericEffectOperatorKind operation, SymbolicTerm current, SymbolicTerm operand)
{
    switch (operation)
    {
        case formalism::NumericEffectOperatorKind::Assign:
            return operand;
        case formalism::NumericEffectOperatorKind::Increase:
            return arithmetic(formalism::ArithmeticOperatorKind::Add, current, operand);
        case formalism::NumericEffectOperatorKind::Decrease:
            return arithmetic(formalism::ArithmeticOperatorKind::Sub, current, operand);
        case formalism::NumericEffectOperatorKind::ScaleUp:
            return arithmetic(formalism::ArithmeticOperatorKind::Mul, current, operand);
        case formalism::NumericEffectOperatorKind::ScaleDown:
            return arithmetic(formalism::ArithmeticOperatorKind::Div, current, operand);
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
            m_constraints.push_back(SymbolicConstraint { holds ? comparator : formalism::negated(comparator), left_node, right_node });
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
        return SymbolicTerm { true, number, SymbolicNodePosition() };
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

SymbolicTerm SymbolicScope::total_cost(std::uint32_t fterm, ygg::float_t number)
{
    auto rest = std::optional<SymbolicNodePosition> {};
    const auto written = std::ranges::find(m_total_cost, fterm, &SymbolicValue::fterm);
    if (written != m_total_cost.end())
    {
        if (written->node != written_number)
            rest = written->node;
    }
    else
    {
        const auto parent = std::ranges::find(m_parts->total_cost_values, fterm, &SymbolicValue::fterm);
        if (parent != m_parts->total_cost_values.end())
            rest = parent->node;
    }
    if (!rest.has_value())
        return SymbolicTerm { true, number, SymbolicNodePosition() };
    if (const auto fixed = number_of(*rest); fixed.has_value())
        return SymbolicTerm { true, number + *fixed, SymbolicNodePosition() };
    return arithmetic(formalism::ArithmeticOperatorKind::Add, SymbolicTerm { true, number, SymbolicNodePosition() }, SymbolicTerm { false, 0, *rest });
}

void SymbolicScope::accumulate(std::uint32_t fterm, formalism::NumericEffectOperatorKind operation, ygg::float_t& number, SymbolicTerm operand)
{
    const auto write_rest = [&](SymbolicNodePosition node)
    {
        const auto removed = std::ranges::remove_if(m_total_cost, [&](const SymbolicValue& each) { return each.fterm == fterm; });
        m_total_cost.erase(removed.begin(), removed.end());
        m_total_cost.push_back(SymbolicValue { fterm, node });
    };
    const auto additive = operation == formalism::NumericEffectOperatorKind::Increase || operation == formalism::NumericEffectOperatorKind::Decrease;
    if (additive && operand.constant)
    {
        number = formalism::apply(operation, number, operand.value);
        return;
    }
    const auto whole = total_cost(fterm, 0);
    if (additive)
    {
        // The rest so far (0 where there is none) and the increment.
        const auto rest = arithmetic(operation == formalism::NumericEffectOperatorKind::Increase ? formalism::ArithmeticOperatorKind::Add : formalism::ArithmeticOperatorKind::Sub, whole, operand);
        write_rest(rest.constant ? written_number : rest.node);
        if (rest.constant)
            number += rest.value;
        return;
    }
    const auto result = apply(operation, arithmetic(formalism::ArithmeticOperatorKind::Add, SymbolicTerm { true, number, SymbolicNodePosition() }, whole), operand);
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
    m_total_cost.resize(mark.total_cost);
}

void SymbolicScope::write_into(TimelineBuilder& parts) const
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
    for (const auto& written : m_total_cost)
    {
        const auto removed = std::ranges::remove_if(parts.total_cost_values, [&](const SymbolicValue& value) { return value.fterm == written.fterm; });
        parts.total_cost_values.erase(removed.begin(), removed.end());
        if (written.node != written_number)
            parts.total_cost_values.push_back(written);
    }
    std::ranges::sort(parts.total_cost_values, {}, &SymbolicValue::fterm);
    for (const auto& constraint : m_constraints)
        parts.constraints.push_back(constraint);
}

}
