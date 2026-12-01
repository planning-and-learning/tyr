// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_HPP_

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/timeline_builder.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <urd/elements/concepts.hpp>
#include <urd/elements/handle.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// The case of a transition: which side each condition over a value that depends on a duration not fixed yet takes
/// (Split). The k-th condition the transition decides takes the case's k-th side (1: it holds; none past
/// its sides: it does not hold); one equal to a condition decided before in the transition (the same comparison of the
/// same expressions) the side that one took. A transition's cases form a tree of its decisions: the environments generate
/// each leaf as a successor of its own, its sides (up to its last that holds) in its label (Transition::branch).
class SymbolicCases
{
public:
    /// Starts deciding the case `sides`: nothing decided yet.
    void begin(std::span<const std::uint8_t> sides);

    /// Starts deciding the case where no condition holds, its buffers kept (what a pooled one drawn again starts as).
    void clear() { begin({}); }

    /// How many conditions it decided.
    [[nodiscard]] std::size_t decided() const noexcept { return m_decided; }

    /// The side of `left comparator right` (nodes of `nodes`, neither a number): the side an equal comparison took, or
    /// the case's next side.
    bool decide(formalism::BooleanOperatorKind comparator, const SymbolicNodes& nodes, SymbolicNodePosition left, SymbolicNodePosition right);

    /// The side of a condition on time (a monitor's: t_j - t_i ≤ bound, or which other condition `key` names): the side
    /// an equal one took in the transition, or the case's next side. The outcomes of one transition share its sides: the
    /// schedule is one, whatever nature picks.
    bool decide(Timepoint i, Timepoint j, ygg::float_t bound, bool strict);

private:
    /// A range of m_decision_nodes: [first, last).
    struct Range
    {
        std::size_t first;
        std::size_t last;
    };

    /// A decided comparison: its sides' expressions (each copied alone: copy_side) and its side.
    struct Decision
    {
        formalism::BooleanOperatorKind comparator;
        Range left;
        Range right;
        bool holds;
    };

    /// Copies the expression at `node` of `nodes` alone into `side` (its nodes from 0, equal ones once): two equal
    /// expressions copy to equal sides wherever they are.
    void copy_side(const SymbolicNodes& nodes, SymbolicNodePosition node, SymbolicNodes& side);

    /// Appends `side` to m_decision_nodes: its range there.
    Range keep(const SymbolicNodes& side);

    /// Whether the decided side at `range` equals `side`.
    [[nodiscard]] bool equal(Range range, const SymbolicNodes& side) const;

    /// A decided condition on time and its side.
    struct TimeDecision
    {
        Timepoint i;
        Timepoint j;
        ygg::float_t bound;
        bool strict;
        bool holds;
    };

    std::vector<std::uint8_t> m_sides;
    std::size_t m_decided = 0;
    std::vector<TimeDecision> m_time_decisions;
    std::vector<Decision> m_decisions;
    SymbolicNodes m_decision_nodes;
    SymbolicNodes m_left;
    SymbolicNodes m_right;
    std::vector<SymbolicNodePosition> m_copied;

public:
    /// Its buffers, which begin() empties (urd::clear_fields: their capacity kept).
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"sides", &SymbolicCases::m_sides>,
                           urd::field<"decided", &SymbolicCases::m_decided>,
                           urd::field<"time_decisions", &SymbolicCases::m_time_decisions>,
                           urd::field<"decisions", &SymbolicCases::m_decisions>,
                           urd::field<"decision_nodes", &SymbolicCases::m_decision_nodes>,
                           urd::field<"left", &SymbolicCases::m_left>,
                           urd::field<"right", &SymbolicCases::m_right>,
                           urd::field<"copied", &SymbolicCases::m_copied>> {};
    }
};

}

#endif
