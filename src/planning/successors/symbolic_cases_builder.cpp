// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/symbolic_cases_builder.hpp"

#include "tyr/planning/states/state_symbol_repository.hpp"

#include <algorithm>
#include <cstdint>
#include <span>
#include <urd/elements/handle.hpp>

namespace planning = tyr::planning;
namespace formalism = tyr::formalism;

template<typename C>
void urd::builder<planning::SymbolicCases, C>::begin(std::span<const std::uint8_t> case_sides)
{
    urd::clear_fields(*this);
    sides.assign(case_sides.begin(), case_sides.end());
}

template<typename C>
bool urd::builder<planning::SymbolicCases, C>::next_side()
{
    const auto holds = decided < sides.size() && sides[decided] != 0;
    ++decided;
    return holds;
}

template<typename C>
void urd::builder<planning::SymbolicCases, C>::copy_side(const urd::built_t<urd::flat_vector<planning::FlatSymbolicNode>, C>& nodes, planning::SymbolicNodePosition node, urd::built_t<urd::flat_vector<planning::FlatSymbolicNode>, C>& side)
{
    side.clear();
    copied.assign(nodes.size(), planning::unassigned_node);
    static_cast<void>(planning::import_expression(nodes, node, side, 0, std::span<planning::SymbolicNodePosition>(copied), [](planning::DurationPosition position) { return position; }));
}

template<typename C>
std::uint32_t urd::builder<planning::SymbolicCases, C>::keep(const urd::built_t<urd::flat_vector<planning::FlatSymbolicNode>, C>& side)
{
    const auto first = static_cast<std::uint32_t>(decision_nodes.size());
    for (const auto& node : side)
        decision_nodes.push_back(node);
    return first;
}

template<typename C>
bool urd::builder<planning::SymbolicCases, C>::equal(std::uint32_t first, std::uint32_t last, const urd::built_t<urd::flat_vector<planning::FlatSymbolicNode>, C>& side) const
{
    return std::ranges::equal(std::span(decision_nodes).subspan(first, last - first),
                              side,
                              [](const planning::SymbolicNode& lhs, const planning::SymbolicNode& rhs) { return lhs == rhs; });
}

template<typename C>
bool urd::builder<planning::SymbolicCases, C>::decide(planning::Timepoint i, planning::Timepoint j, ygg::float_t bound, bool strict)
{
    for (const auto& decision : time_decisions)
        if (decision.i == i && decision.j == j && decision.bound == bound && decision.strict == strict)
            return decision.holds;
    const auto holds = next_side();
    time_decisions.push_back(planning::TimeDecision { i, j, bound, strict, holds });
    return holds;
}

template<typename C>
bool urd::builder<planning::SymbolicCases, C>::decide(formalism::BooleanOperatorKind comparator, const urd::built_t<urd::flat_vector<planning::FlatSymbolicNode>, C>& nodes, planning::SymbolicNodePosition left_side, planning::SymbolicNodePosition right_side)
{
    copy_side(nodes, left_side, left);
    copy_side(nodes, right_side, right);
    for (const auto& decision : decisions)
        if (decision.comparator == comparator && equal(decision.left_first, decision.left_last, left) && equal(decision.right_first, decision.right_last, right))
            return decision.holds;
    const auto holds = next_side();
    const auto left_first = keep(left);
    const auto right_first = keep(right);
    decisions.push_back(planning::SymbolicDecision { comparator,
                                                    left_first,
                                                    right_first,
                                                    right_first,
                                                    static_cast<std::uint32_t>(decision_nodes.size()),
                                                    holds });
    return holds;
}

template struct urd::builder<planning::SymbolicCases, planning::StateSymbolRepository>;
