// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_HPP_

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <urd/elements/handle.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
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
};

/// The case a transition is applied in, being decided: the side each condition over a value that depends on a duration
/// not fixed yet takes in order (`sides`; one not listed fails), how many it decided, the comparisons and conditions on
/// time it decided (an equal one takes the same side), and its scratch copies of a comparison's sides. The transitions
/// of one state share one, begun per case. Pooled: begin() empties it (urd::clear_fields), its buffers kept.
struct SymbolicCases
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): what it works on, read by its users.
    urd::Store<urd::sequence<std::uint8_t>> sides;
    std::uint32_t decided = 0;
    urd::Store<urd::sequence<TimeDecision>> time_decisions;
    urd::Store<urd::sequence<SymbolicDecision>> decisions;
    SymbolicNodeList decision_nodes;
    SymbolicNodeList left;
    SymbolicNodeList right;
    urd::Store<urd::sequence<SymbolicNodePosition>> copied;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// Starts deciding the case `case_sides`: nothing decided yet.
    void begin(std::span<const std::uint8_t> case_sides);

    /// The side of `left comparator right` (nodes of `nodes`, neither a number): the side an equal comparison took, or
    /// the case's next side.
    bool decide(::tyr::formalism::BooleanOperatorKind comparator,
                const SymbolicNodeList& nodes,
                ::tyr::planning::SymbolicNodePosition left_side,
                ::tyr::planning::SymbolicNodePosition right_side);

    /// The side of a condition on time (a monitor's: t_j - t_i <= bound): the side an equal one took in the transition,
    /// or the case's next side. The outcomes of one transition share its sides: the schedule is one, whatever nature
    /// picks.
    bool decide(::tyr::planning::Timepoint i, ::tyr::planning::Timepoint j, ygg::float_t bound, bool strict);

private:
    /// The case's next side (false where it lists none), counted as decided.
    bool next_side();

    /// Copies the expression at `node` of `nodes` alone into `side` (its nodes from 0, equal ones once): two equal
    /// expressions copy to equal sides wherever they are.
    void copy_side(const SymbolicNodeList& nodes,
                   ::tyr::planning::SymbolicNodePosition node,
                   SymbolicNodeList& side);

    /// Appends `side` to decision_nodes: its first position there.
    std::uint32_t keep(const SymbolicNodeList& side);

    /// Whether the decided side [first, last) of decision_nodes equals `side`.
    [[nodiscard]] bool equal(std::uint32_t first, std::uint32_t last, const SymbolicNodeList& side) const;

public:
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"sides", &SymbolicCases::sides>,
                           urd::field<"decided", &SymbolicCases::decided>,
                           urd::field<"time_decisions", &SymbolicCases::time_decisions>,
                           urd::field<"decisions", &SymbolicCases::decisions>,
                           urd::field<"decision_nodes", &SymbolicCases::decision_nodes>,
                           urd::field<"left", &SymbolicCases::left>,
                           urd::field<"right", &SymbolicCases::right>,
                           urd::field<"copied", &SymbolicCases::copied>> {};
    }
};
}  // namespace tyr::planning

#endif
