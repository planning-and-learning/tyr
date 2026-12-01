// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_DATA_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_DATA_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// What a transition's evaluation added to its parent's timeline: the duration variable ?duration reads (and its value where its
/// bounds fix it), its pool of expression nodes (the parent's, then those evaluation added), the values its effects
/// wrote (written_number: a number again), the constraints its conditions committed, and total-cost's pending part.
/// Never interned: a builder of it is what evaluation works in (symbolic_scope_builder.hpp).
template<>
struct data<::tyr::planning::SymbolicScope>
{
    urd::key<::tyr::planning::SymbolicScope> index;
    urd::flat_optional<::tyr::planning::DurationPosition> variable;
    urd::flat_optional<ygg::float_t> fixed;
    urd::flat_vector<::tyr::planning::FlatSymbolicNode> nodes;
    urd::flat_vector<::tyr::planning::SymbolicValue> written;
    urd::flat_vector<::tyr::planning::SymbolicConstraint> constraints;
    urd::flat_optional<::tyr::planning::SymbolicNodePosition> pending_total_cost;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variable", &data::variable>,
                           urd::field<"fixed", &data::fixed>,
                           urd::field<"nodes", &data::nodes>,
                           urd::field<"written", &data::written>,
                           urd::field<"constraints", &data::constraints>,
                           urd::field<"pending_total_cost", &data::pending_total_cost>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::SymbolicScope> key() const noexcept { return index; }
};
}  // namespace urd

#endif
