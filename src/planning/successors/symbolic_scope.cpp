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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <variant>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

void SymbolicScope::begin(const TimelineBuilder& parts)
{
    m_parts = &parts;
    m_duration.reset();
    m_fixed.reset();
    m_nodes.clear();
    for (const auto& node : parts.nodes)
        m_nodes.push_back(node);
    m_written.clear();
    m_constraints.clear();
    m_pending_total_cost = parts.pending_total_cost;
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
    return fold(m_nodes, node, NumberAlgebra { [&](DurationPosition variable) { return fixed_duration(variable); } });
}

SymbolicNodePosition SymbolicScope::push(SymbolicNode node)
{
    m_nodes.push_back(node);
    return SymbolicNodePosition(static_cast<SymbolicNodePosition::value_type>(m_nodes.size() - 1));
}

SymbolicNodePosition SymbolicScope::number(ygg::float_t value) { return push(SymbolicNumber { value }); }

SymbolicNodePosition SymbolicScope::duration()
{
    if (!m_duration.has_value())
        throw std::logic_error("?duration outside a durative action.");
    if (const auto value = fixed_duration(*m_duration); value.has_value())
        return number(*value);
    return push(SymbolicDuration { *m_duration });
}

SymbolicNodePosition SymbolicScope::parent_value(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm, ygg::float_t stored)
{
    const auto symbolic = std::ranges::find_if(m_parts->values, [&](const SymbolicValue& each) { return each.fterm == fterm; });
    if (symbolic == m_parts->values.end())
        return number(stored);
    if (const auto fixed = number_of(symbolic->node); fixed.has_value())
        return number(*fixed);
    return symbolic->node;
}

SymbolicNodePosition SymbolicScope::apply(formalism::ArithmeticOperatorKind operation, SymbolicNodePosition left, SymbolicNodePosition right)
{
    using enum formalism::ArithmeticOperatorKind;
    const auto left_number = number_of(left);
    const auto right_number = number_of(right);
    if (left_number.has_value() && right_number.has_value())
        return number(formalism::apply(operation, *left_number, *right_number));
    // x + 0, 0 + x, x - 0: x.
    if (operation == Add && left_number == ygg::float_t { 0 })
        return right;
    if ((operation == Add || operation == Sub) && right_number == ygg::float_t { 0 })
        return left;
    return push(SymbolicOperation { operation, left, right });
}

SymbolicNodePosition SymbolicScope::apply(formalism::NumericEffectOperatorKind operation, SymbolicNodePosition current, SymbolicNodePosition operand)
{
    const auto operation_on_current = formalism::arithmetic_of(operation);
    return operation_on_current.has_value() ? apply(*operation_on_current, current, operand) : operand;
}

bool SymbolicScope::undefined(SymbolicNodePosition node) const { return std::isnan(number_of(node).value_or(0)); }

bool SymbolicScope::apply(formalism::BooleanOperatorKind comparator, SymbolicNodePosition left, SymbolicNodePosition right, const Undecided& undecided)
{
    const auto left_number = number_of(left);
    const auto right_number = number_of(right);
    if (left_number.has_value() && right_number.has_value())
        return formalism::apply(comparator, *left_number, *right_number);
    if (undefined(left) || undefined(right))
        return false;
    return std::visit(
        [&]<typename D>(const D& decision)
        {
            if constexpr (std::same_as<D, Commit>)
            {
                m_constraints.push_back(SymbolicConstraint { comparator, left, right });
                return true;
            }
            else if constexpr (std::same_as<D, Assume>)
                return true;
            else
            {
                const auto side = decision.cases->decide(comparator, m_nodes, left, right);
                m_constraints.push_back(SymbolicConstraint { side ? comparator : formalism::negated(comparator), left, right });
                return side;
            }
        },
        undecided);
}

SymbolicNodePosition SymbolicScope::value(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm, ygg::float_t stored)
{
    const auto written = std::ranges::find_if(m_written, [&](const SymbolicValue& each) { return each.fterm == fterm; });
    if (written == m_written.end())
        return parent_value(fterm, stored);
    if (written->node == written_number)
        return number(stored);
    return written->node;
}

std::optional<ygg::float_t> SymbolicScope::write(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm, SymbolicNodePosition value)
{
    const auto removed = std::ranges::remove_if(m_written, [&](const SymbolicValue& each) { return each.fterm == fterm; });
    m_written.erase(removed.begin(), removed.end());
    if (const auto written = number_of(value); written.has_value())
    {
        m_written.push_back(SymbolicValue { fterm, written_number });
        return written;
    }
    m_written.push_back(SymbolicValue { fterm, value });
    return std::nullopt;
}

SymbolicNodePosition SymbolicScope::total_cost(ygg::float_t accumulated)
{
    const auto accumulator = number(accumulated);
    return m_pending_total_cost.has_value() ? apply(formalism::ArithmeticOperatorKind::Add, accumulator, *m_pending_total_cost) : accumulator;
}

void SymbolicScope::increase_total_cost(ygg::float_t& accumulated, SymbolicNodePosition increment)
{
    if (const auto number = number_of(increment); number.has_value())
        accumulated += *number;
    else
        m_pending_total_cost =
            m_pending_total_cost.has_value() ? apply(formalism::ArithmeticOperatorKind::Add, *m_pending_total_cost, increment) : increment;
}

void SymbolicScope::rewind(const Mark& mark)
{
    m_nodes.resize(mark.nodes);
    m_written.resize(mark.written);
    m_constraints.resize(mark.constraints);
    m_pending_total_cost = mark.pending_total_cost;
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
    parts.pending_total_cost = m_pending_total_cost;
    for (const auto& constraint : m_constraints)
        parts.constraints.push_back(constraint);
}

}
