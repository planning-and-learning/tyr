// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/symbolic_expression.hpp"

#include "../successors/symbolic_nodes.hpp"

#include <optional>
#include <vector>

namespace tyr::planning
{

SymbolicExpression SymbolicExpression::of(const SymbolicNodes& pool, SymbolicNodePosition node)
{
    auto expression = SymbolicExpression {};
    auto copied = std::vector<SymbolicNodePosition>(pool.size(), unassigned_node);
    expression.root = import_expression(pool, node, expression.nodes, 0, copied, [](DurationPosition position) { return position; });
    return expression;
}

SymbolicExpression SymbolicExpression::constant(ygg::float_t value)
{
    auto expression = SymbolicExpression {};
    expression.nodes.push_back(SymbolicNumber { value });
    return expression;
}

std::optional<ygg::float_t> SymbolicExpression::number() const
{ return fold(nodes, root, NumberAlgebra { [](DurationPosition /*variable*/) { return std::optional<ygg::float_t> {}; } }); }

}
