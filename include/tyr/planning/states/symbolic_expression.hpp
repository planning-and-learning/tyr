// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_SYMBOLIC_EXPRESSION_HPP_
#define TYR_PLANNING_STATES_SYMBOLIC_EXPRESSION_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <fmt/base.h>
#include <optional>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::planning
{

/// An expression over the durations of a state, on its own (what a node's metric_expression and total_cost_expression
/// give): its nodes, each operand before its operation, the expression the node at `root`; its DURATION nodes name the
/// durations by their position in the state's timeline. A number where it reads no duration.
struct SymbolicExpression
{
    SymbolicNodes nodes;
    SymbolicNodePosition root;

    /// The expression at `node` of a pool of nodes, imported alone.
    static SymbolicExpression of(const SymbolicNodeList& pool, SymbolicNodePosition node);

    /// A number.
    static SymbolicExpression constant(ygg::float_t value);

    /// Its value where it reads no duration.
    [[nodiscard]] std::optional<ygg::float_t> number() const;

    friend bool operator==(const SymbolicExpression&, const SymbolicExpression&) = default;

    static constexpr std::string_view name = "SymbolicExpression";

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"nodes", &SymbolicExpression::nodes>, urd::field<"root", &SymbolicExpression::root>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

}

/// An expression as PDDL writes one: (op left right), a number as itself, ?d<k> the duration at position k.
template<>
struct fmt::formatter<tyr::planning::SymbolicExpression, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::planning::SymbolicExpression& value, fmt::format_context& ctx) const;
};

#endif
