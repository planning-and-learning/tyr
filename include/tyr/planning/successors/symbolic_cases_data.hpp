// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_DATA_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_DATA_HPP_

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <cstdint>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// A decided comparison: its sides' expressions (each copied alone, its nodes from 0: [left_first, left_last) and
/// [right_first, right_last) of its cases' decision nodes) and the side it took.
struct SymbolicDecision
{
    formalism::BooleanOperatorKind comparator = formalism::BooleanOperatorKind::Eq;
    std::uint32_t left_first = 0;
    std::uint32_t left_last = 0;
    std::uint32_t right_first = 0;
    std::uint32_t right_last = 0;
    bool holds = false;

    friend bool operator==(const SymbolicDecision&, const SymbolicDecision&) = default;

    static constexpr std::string_view name = "SymbolicDecision";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"comparator", &SymbolicDecision::comparator>,
                           urd::field<"left_first", &SymbolicDecision::left_first>,
                           urd::field<"left_last", &SymbolicDecision::left_last>,
                           urd::field<"right_first", &SymbolicDecision::right_first>,
                           urd::field<"right_last", &SymbolicDecision::right_last>,
                           urd::field<"holds", &SymbolicDecision::holds>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<SymbolicDecision>(); }
};

/// A decided condition on time (a monitor's: t_j - t_i <= bound, < where strict) and the side it took.
struct TimeDecision
{
    Timepoint i;
    Timepoint j;
    ygg::float_t bound = 0;
    bool strict = false;
    bool holds = false;

    friend bool operator==(const TimeDecision&, const TimeDecision&) = default;

    static constexpr std::string_view name = "TimeDecision";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"i", &TimeDecision::i>,
                           urd::field<"j", &TimeDecision::j>,
                           urd::field<"bound", &TimeDecision::bound>,
                           urd::field<"strict", &TimeDecision::strict>,
                           urd::field<"holds", &TimeDecision::holds>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<TimeDecision>(); }
};

}

namespace urd
{
/// The case a transition is applied in: the side each condition over a value that depends on a duration not fixed yet
/// takes in order (`sides`; one not listed fails), how many it decided, the comparisons and conditions on time it
/// decided (an equal one takes the same side), and its scratch copies of a comparison's sides. Never interned: a builder
/// of it is what a transition decides in (symbolic_cases_builder.hpp).
template<>
struct data<::tyr::planning::SymbolicCases>
{
    urd::key<::tyr::planning::SymbolicCases> index;
    urd::flat_vector<std::uint8_t> sides;
    std::uint32_t decided = 0;
    urd::flat_vector<::tyr::planning::TimeDecision> time_decisions;
    urd::flat_vector<::tyr::planning::SymbolicDecision> decisions;
    urd::flat_vector<::tyr::planning::FlatSymbolicNode> decision_nodes;
    urd::flat_vector<::tyr::planning::FlatSymbolicNode> left;
    urd::flat_vector<::tyr::planning::FlatSymbolicNode> right;
    urd::flat_vector<::tyr::planning::SymbolicNodePosition> copied;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"sides", &data::sides>,
                           urd::field<"decided", &data::decided>,
                           urd::field<"time_decisions", &data::time_decisions>,
                           urd::field<"decisions", &data::decisions>,
                           urd::field<"decision_nodes", &data::decision_nodes>,
                           urd::field<"left", &data::left>,
                           urd::field<"right", &data::right>,
                           urd::field<"copied", &data::copied>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::SymbolicCases> key() const noexcept { return index; }
};
}  // namespace urd

#endif
