// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/symbolic_scope.hpp"

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <urd/elements/handle.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>

namespace planning = tyr::planning;
namespace formalism = tyr::formalism;

void planning::SymbolicScope::begin(const planning::TimelineBuilder& parent)
{
    urd::clear_fields(*this);
    for (const auto& node : parent.nodes)
        nodes.push_back(static_cast<const planning::SymbolicNode&>(node));
    pending_total_cost = parent.pending_total_cost;
}

void planning::SymbolicScope::set_duration(const planning::TimelineBuilder& parent, planning::DurationPosition position, std::optional<ygg::float_t> value)
{
    const auto fixed = value.has_value() ? value : parent.fixed_duration(position);
    if (fixed.has_value())
        duration = planning::SymbolicNumber { *fixed };
    else
        duration = planning::SymbolicDuration { position };
    // A value the transition fixes (its bounds), which the parent's pool does not know yet.
    if (value.has_value())
        planning::substitute(nodes, [&](planning::DurationPosition each) { return each == position ? value : std::nullopt; });
}

std::optional<ygg::float_t> planning::SymbolicScope::number_of(planning::SymbolicNodePosition node) const { return planning::number_of(nodes, node); }

planning::SymbolicNodePosition planning::SymbolicScope::push(planning::SymbolicNode node)
{
    nodes.push_back(node);
    return planning::SymbolicNodePosition(static_cast<planning::SymbolicNodePosition::value_type>(nodes.size() - 1));
}

planning::SymbolicNodePosition planning::SymbolicScope::number(ygg::float_t value) { return push(planning::SymbolicNumber { value }); }

planning::SymbolicNodePosition planning::SymbolicScope::duration_value()
{
    if (!duration.has_value())
        throw std::logic_error("?duration outside a durative action.");
    return std::visit([&](const auto& node) { return push(node); }, *duration);
}

planning::SymbolicNodePosition planning::SymbolicScope::parent_value(const planning::TimelineBuilder& parent, urd::index<formalism::FunctionTerm<tyr::GroundTag, formalism::FluentTag>> fterm, ygg::float_t stored)
{
    const auto symbolic = std::ranges::find_if(parent.values, [&](const planning::SymbolicValue& each) { return each.fterm == fterm; });
    if (symbolic == parent.values.end())
        return number(stored);
    return symbolic->node;
}

planning::SymbolicNodePosition planning::SymbolicScope::apply(formalism::ArithmeticOperatorKind operation, planning::SymbolicNodePosition left, planning::SymbolicNodePosition right)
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
    return push(planning::SymbolicOperation { operation, left, right });
}

planning::SymbolicNodePosition planning::SymbolicScope::apply(formalism::NumericEffectOperatorKind operation, planning::SymbolicNodePosition current, planning::SymbolicNodePosition operand)
{
    const auto operation_on_current = formalism::arithmetic_of(operation);
    return operation_on_current.has_value() ? apply(*operation_on_current, current, operand) : operand;
}

bool planning::SymbolicScope::undefined(planning::SymbolicNodePosition node) const
{
    const auto value = number_of(node);
    return value.has_value() && std::isnan(*value);
}

bool planning::SymbolicScope::apply(formalism::BooleanOperatorKind comparator, planning::SymbolicNodePosition left, planning::SymbolicNodePosition right, const planning::Undecided& undecided)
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
            if constexpr (std::same_as<D, planning::Commit>)
            {
                constraints.push_back(planning::SymbolicConstraint { comparator, left, right });
                return true;
            }
            else if constexpr (std::same_as<D, planning::Assume>)
                return true;
            else
            {
                const auto side = decision.cases->decide(comparator, nodes, left, right);
                constraints.push_back(planning::SymbolicConstraint { side ? comparator : formalism::negated(comparator), left, right });
                return side;
            }
        },
        undecided);
}

planning::SymbolicNodePosition planning::SymbolicScope::value(const planning::TimelineBuilder& parent, urd::index<formalism::FunctionTerm<tyr::GroundTag, formalism::FluentTag>> fterm, ygg::float_t stored)
{
    const auto own = std::ranges::find_if(written, [&](const planning::SymbolicValue& each) { return each.fterm == fterm; });
    if (own == written.end())
        return parent_value(parent, fterm, stored);
    if (own->node == planning::written_number)
        return number(stored);
    return own->node;
}

std::optional<ygg::float_t> planning::SymbolicScope::write(urd::index<formalism::FunctionTerm<tyr::GroundTag, formalism::FluentTag>> fterm, planning::SymbolicNodePosition value)
{
    const auto removed = std::ranges::remove_if(written, [&](const planning::SymbolicValue& each) { return each.fterm == fterm; });
    written.erase(removed.begin(), removed.end());
    if (const auto number = number_of(value); number.has_value())
    {
        written.push_back(planning::SymbolicValue { fterm, planning::written_number });
        return number;
    }
    written.push_back(planning::SymbolicValue { fterm, value });
    return std::nullopt;
}

planning::SymbolicNodePosition planning::SymbolicScope::total_cost(ygg::float_t accumulated)
{
    const auto accumulator = number(accumulated);
    return pending_total_cost.has_value() ? apply(formalism::ArithmeticOperatorKind::Add, accumulator, *pending_total_cost) : accumulator;
}

void planning::SymbolicScope::increase_total_cost(ygg::float_t& accumulated, planning::SymbolicNodePosition increment)
{
    if (const auto value = number_of(increment); value.has_value())
        accumulated += *value;
    else
        pending_total_cost = pending_total_cost.has_value() ? apply(formalism::ArithmeticOperatorKind::Add, *pending_total_cost, increment) : increment;
}

void planning::SymbolicScope::rewind(const Mark& mark)
{
    nodes.resize(mark.nodes);
    written.resize(mark.written);
    constraints.resize(mark.constraints);
    pending_total_cost = mark.pending_total_cost;
}

void planning::SymbolicScope::write_into(planning::TimelineBuilder& successor) const
{
    successor.nodes.clear();
    for (const auto& node : nodes)
        successor.nodes.push_back(node);
    for (const auto& own : written)
    {
        const auto removed = std::ranges::remove_if(successor.values, [&](const planning::SymbolicValue& each) { return each.fterm == own.fterm; });
        successor.values.erase(removed.begin(), removed.end());
        if (own.node != planning::written_number)
            successor.values.push_back(own);
    }
    std::ranges::sort(successor.values, {}, &planning::SymbolicValue::fterm);
    successor.pending_total_cost = pending_total_cost;
    for (const auto& constraint : constraints)
        successor.constraints.push_back(constraint);
}

