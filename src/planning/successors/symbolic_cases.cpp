// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/symbolic_cases.hpp"

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"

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

void SymbolicCases::begin(std::span<const std::uint8_t> sides)
{
    m_sides.assign(sides.begin(), sides.end());
    m_decided = 0;
    m_decisions.clear();
    m_decision_nodes.clear();
    m_time_decisions.clear();
}

void SymbolicCases::copy_side(const SymbolicNodes& nodes, SymbolicNodePosition node, SymbolicNodes& side)
{
    side.clear();
    m_copied.assign(nodes.size(), unassigned_node);
    static_cast<void>(import_expression(nodes, node, side, 0, m_copied, [](DurationPosition position) { return position; }));
}

SymbolicCases::Range SymbolicCases::keep(const SymbolicNodes& side)
{
    const auto first = m_decision_nodes.size();
    for (const auto& node : side)
        m_decision_nodes.push_back(node);
    return Range { first, m_decision_nodes.size() };
}

bool SymbolicCases::equal(Range range, const SymbolicNodes& side) const
{
    return std::ranges::equal(std::span(m_decision_nodes).subspan(range.first, range.last - range.first),
                              side,
                              [](const SymbolicNode& lhs, const SymbolicNode& rhs) { return lhs == rhs; });
}

bool SymbolicCases::decide(Timepoint i, Timepoint j, ygg::float_t bound, bool strict)
{
    for (const auto& decision : m_time_decisions)
        if (decision.i == i && decision.j == j && decision.bound == bound && decision.strict == strict)
            return decision.holds;
    const auto holds = m_decided < m_sides.size() && m_sides[m_decided] != 0;
    ++m_decided;
    m_time_decisions.push_back(TimeDecision { i, j, bound, strict, holds });
    return holds;
}

bool SymbolicCases::decide(formalism::BooleanOperatorKind comparator, const SymbolicNodes& nodes, SymbolicNodePosition left, SymbolicNodePosition right)
{
    copy_side(nodes, left, m_left);
    copy_side(nodes, right, m_right);
    for (const auto& decision : m_decisions)
        if (decision.comparator == comparator && equal(decision.left, m_left) && equal(decision.right, m_right))
            return decision.holds;
    const auto holds = m_decided < m_sides.size() && m_sides[m_decided] != 0;
    ++m_decided;
    const auto left_range = keep(m_left);
    m_decisions.push_back(Decision { comparator, left_range, keep(m_right), holds });
    return holds;
}

}
