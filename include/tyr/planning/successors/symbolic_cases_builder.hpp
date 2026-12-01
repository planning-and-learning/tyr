// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_BUILDER_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_CASES_BUILDER_HPP_

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/symbolic_cases_data.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/handle.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// The case a transition is applied in, being decided (symbolic_cases_data.hpp): the transitions of one state share one
/// builder, begun per case. Pooled: begin() empties it (urd::clear_fields), its buffers kept.
template<typename C>
struct builder<::tyr::planning::SymbolicCases, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::key<::tyr::planning::SymbolicCases> index;
    urd::built_t<urd::flat_vector<std::uint8_t>, C> sides;
    urd::built_t<std::uint32_t, C> decided;
    urd::built_t<urd::flat_vector<::tyr::planning::TimeDecision>, C> time_decisions;
    urd::built_t<urd::flat_vector<::tyr::planning::SymbolicDecision>, C> decisions;
    urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C> decision_nodes;
    urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C> left;
    urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C> right;
    urd::built_t<urd::flat_vector<::tyr::planning::SymbolicNodePosition>, C> copied;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// The case where no condition holds, nothing decided (a worker holds one before it begins any).
    builder() { urd::clear_fields(*this); }

    /// Starts deciding the case `case_sides`: nothing decided yet.
    void begin(std::span<const std::uint8_t> case_sides);

    /// The side of `left comparator right` (nodes of `nodes`, neither a number): the side an equal comparison took, or
    /// the case's next side.
    bool decide(::tyr::formalism::BooleanOperatorKind comparator,
                const urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C>& nodes,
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
    void copy_side(const urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C>& nodes,
                   ::tyr::planning::SymbolicNodePosition node,
                   urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C>& side);

    /// Appends `side` to decision_nodes: its first position there.
    std::uint32_t keep(const urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C>& side);

    /// Whether the decided side [first, last) of decision_nodes equals `side`.
    [[nodiscard]] bool equal(std::uint32_t first, std::uint32_t last, const urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C>& side) const;

public:
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"sides", &builder::sides>,
                           urd::field<"decided", &builder::decided>,
                           urd::field<"time_decisions", &builder::time_decisions>,
                           urd::field<"decisions", &builder::decisions>,
                           urd::field<"decision_nodes", &builder::decision_nodes>,
                           urd::field<"left", &builder::left>,
                           urd::field<"right", &builder::right>,
                           urd::field<"copied", &builder::copied>> {};
    }
};
}  // namespace urd

#endif
