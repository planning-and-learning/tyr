// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_PARTS_HPP_
#define TYR_PLANNING_STATES_TIMELINE_PARTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/declarations.hpp"

#include <algorithm>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>

// The values a timeline's record lists (timeline_data.hpp): plain values, each read and compared by its fields.

namespace tyr::planning
{

/// The separation of interfering happenings (PDDL 2.1's epsilon), and how far inside a strict bound a schedule chooses a
/// time (earliest_time).
inline constexpr ygg::float_t temporal_epsilon = static_cast<ygg::float_t>(0.001);
inline constexpr ygg::float_t temporal_infinity = std::numeric_limits<ygg::float_t>::infinity();

/// A bound on a difference of timepoints: t_j - t_i <= value, or < value where it is strict (a duration constraint with <
/// or >). Bounds add as their values do, strict if either is; of two bounds with equal values the strict one is the
/// tighter. Compared (<=>) by value, then strictness: an order for canonical sorting, not tightness (tighter).
struct TemporalBound
{
    ygg::float_t value = 0;
    bool strict = false;

    friend constexpr TemporalBound operator+(TemporalBound lhs, TemporalBound rhs) noexcept
    { return TemporalBound { lhs.value + rhs.value, lhs.strict || rhs.strict }; }

    friend constexpr bool operator==(const TemporalBound&, const TemporalBound&) = default;
    friend constexpr auto operator<=>(const TemporalBound&, const TemporalBound&) = default;

    /// Whether `lhs`, as an upper bound, is tighter than `rhs`: a smaller value, or the same value, strict where `rhs` is
    /// not.
    [[nodiscard]] static constexpr bool tighter(TemporalBound lhs, TemporalBound rhs) noexcept
    { return lhs.value < rhs.value || (lhs.value == rhs.value && lhs.strict && !rhs.strict); }

    /// The tighter of two upper bounds (tighter), and of two lower bounds (the greater value; at equal values the strict
    /// one).
    [[nodiscard]] static constexpr TemporalBound tighter_upper(TemporalBound lhs, TemporalBound rhs) noexcept { return tighter(lhs, rhs) ? lhs : rhs; }

    [[nodiscard]] static constexpr TemporalBound tighter_lower(TemporalBound lhs, TemporalBound rhs) noexcept
    { return lhs.value > rhs.value || (lhs.value == rhs.value && lhs.strict && !rhs.strict) ? lhs : rhs; }

    /// Whether some value lies at or above `lower` and at or below `upper`, each excluded where it is strict.
    [[nodiscard]] static constexpr bool admits(TemporalBound lower, TemporalBound upper) noexcept
    { return lower.value < upper.value || (lower.value == upper.value && !lower.strict && !upper.strict); }

    static constexpr std::string_view name = "TemporalBound";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"value", &TemporalBound::value>, urd::field<"strict", &TemporalBound::strict>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<TemporalBound>(); }
};

/// No bound.
inline constexpr TemporalBound temporal_unbounded = TemporalBound { temporal_infinity, false };

/// A timepoint of the frontier and what it is the frontier of: an FDR variable, a fluent function term (by index), or a
/// monitor window's anchor (by its number).
struct FrontierEntry
{
    std::uint32_t variable = 0;
    Timepoint timepoint;

    friend bool operator==(const FrontierEntry&, const FrontierEntry&) = default;
    friend auto operator<=>(const FrontierEntry&, const FrontierEntry&) = default;

    static constexpr std::string_view name = "FrontierEntry";

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"variable", &FrontierEntry::variable>, urd::field<"timepoint", &FrontierEntry::timepoint>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<FrontierEntry>(); }
};

/// The key of an action binding (a row of its action).
using ActionRowKey = urd::key<formalism::ActionVariant<LiftedTag>, ygg::Row<formalism::ActionVariant<LiftedTag>>>;

/// A durative action started and not ended: its binding, the timepoint of its start, the bounds of its duration
/// (evaluated at its start: ?duration's; each strict where a duration constraint with < or > gave it), and its duration
/// variable (its position in Timeline's durations).
struct OpenAction
{
    ActionRowKey action;
    Timepoint start;
    TemporalBound min_duration = TemporalBound { 0, false };
    TemporalBound max_duration = temporal_unbounded;
    DurationPosition duration;

    friend bool operator==(const OpenAction&, const OpenAction&) = default;

    static constexpr std::string_view name = "OpenAction";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"action", &OpenAction::action>,
                           urd::field<"start", &OpenAction::start>,
                           urd::field<"min_duration", &OpenAction::min_duration>,
                           urd::field<"max_duration", &OpenAction::max_duration>,
                           urd::field<"duration", &OpenAction::duration>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<OpenAction>(); }
};

/// The end a duration variable has while its action runs.
inline constexpr Timepoint open_end = Timepoint(std::numeric_limits<Timepoint::value_type>::max());

/// The duration of a durative action a state still reads: the timepoints of its start and of its end (open_end while the
/// action runs; then it is a solver variable within its open action's bounds), so that it is t_end - t_start once the
/// action ended. A state keeps it while its action runs or a symbolic value or constraint reads it.
struct DurationVariable
{
    Timepoint start;
    Timepoint end = open_end;

    friend bool operator==(const DurationVariable&, const DurationVariable&) = default;
    friend auto operator<=>(const DurationVariable&, const DurationVariable&) = default;

    static constexpr std::string_view name = "DurationVariable";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"start", &DurationVariable::start>, urd::field<"end", &DurationVariable::end>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<DurationVariable>(); }
};

/// A node not copied yet (import_expression).
inline constexpr SymbolicNodePosition unassigned_node = SymbolicNodePosition(std::numeric_limits<SymbolicNodePosition::value_type>::max());

/// A number in an expression over durations.
struct SymbolicNumber
{
    ygg::float_t value = 0;

    friend bool operator==(const SymbolicNumber&, const SymbolicNumber&) = default;

    static constexpr std::string_view name = "SymbolicNumber";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"value", &SymbolicNumber::value>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<SymbolicNumber>(); }
};

/// The duration variable at `position` of a state's durations (Timeline's durations).
struct SymbolicDuration
{
    DurationPosition position;

    friend bool operator==(const SymbolicDuration&, const SymbolicDuration&) = default;

    static constexpr std::string_view name = "SymbolicDuration";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"position", &SymbolicDuration::position>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<SymbolicDuration>(); }
};

/// An arithmetic operation on the nodes at `left` and `right` (earlier in the pool).
struct SymbolicOperation
{
    formalism::ArithmeticOperatorKind operation = formalism::ArithmeticOperatorKind::Add;
    SymbolicNodePosition left;
    SymbolicNodePosition right;

    friend bool operator==(const SymbolicOperation&, const SymbolicOperation&) = default;

    static constexpr std::string_view name = "SymbolicOperation";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"operation", &SymbolicOperation::operation>,
                           urd::field<"left", &SymbolicOperation::left>,
                           urd::field<"right", &SymbolicOperation::right>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<SymbolicOperation>(); }
};

/// A node of an expression over duration variables (any arithmetic PDDL allows: + - * /, nonlinear included), in a pool
/// whose nodes come after their operands (a timeline's nodes), as a record holds it; its builder holds each as the
/// std::variant of the same alternatives (urd::variant_child), SymbolicNode.
using FlatSymbolicNode = urd::flat_variant<SymbolicNumber, SymbolicDuration, SymbolicOperation>;
using SymbolicNode = std::variant<SymbolicNumber, SymbolicDuration, SymbolicOperation>;

/// A pool of expression nodes as a builder holds it (a timeline builder's nodes, and scratch pools of them).
using SymbolicNodes = urd::built_t<urd::flat_vector<FlatSymbolicNode>, StateSymbolRepository>;

/// What an algebra over expressions of durations computes (fold): its value of a number, of a duration variable, and of
/// an operation from its operands' values.
template<typename A>
concept SymbolicAlgebra = requires(const A& algebra, ygg::float_t value, DurationPosition position, formalism::ArithmeticOperatorKind operation) {
    typename A::Value;
    { algebra.number(value) } -> std::same_as<typename A::Value>;
    { algebra.duration(position) } -> std::same_as<typename A::Value>;
    { algebra.operation(operation, std::declval<const typename A::Value&>(), std::declval<const typename A::Value&>()) } -> std::same_as<typename A::Value>;
};

/// The value `algebra` gives the expression at `node` of `nodes`: its operands' values first, then its own.
template<SymbolicAlgebra Algebra, typename Nodes>
typename Algebra::Value fold(const Nodes& nodes, SymbolicNodePosition node, const Algebra& algebra)
{
    return std::visit(
        [&]<typename Node>(const Node& part) -> typename Algebra::Value
        {
            if constexpr (std::same_as<Node, SymbolicNumber>)
                return algebra.number(part.value);
            else if constexpr (std::same_as<Node, SymbolicDuration>)
                return algebra.duration(part.position);
            else
                return algebra.operation(part.operation, fold(nodes, part.left, algebra), fold(nodes, part.right, algebra));
        },
        static_cast<const SymbolicNode&>(nodes[node.value]));
}

/// The number the node `node` of `nodes` is; none where it reads a duration not fixed yet (a pool keeps its numbers
/// folded: substitute).
template<typename Nodes>
std::optional<ygg::float_t> number_of(const Nodes& nodes, SymbolicNodePosition node)
{
    const auto* number = std::get_if<SymbolicNumber>(&static_cast<const SymbolicNode&>(nodes[node.value]));
    if (number == nullptr)
        return std::nullopt;
    return number->value;
}

/// Makes each duration of `nodes` that `fixed(position)` gives a value that number, and each operation whose operands
/// are numbers then its number: in place, each node after its operands, so that a node is a number exactly where every
/// duration it reads is fixed.
template<typename Fixed>
void substitute(SymbolicNodes& nodes, const Fixed& fixed)
{
    for (auto& node : nodes)
    {
        auto value = std::optional<ygg::float_t> {};
        if (const auto* duration = std::get_if<SymbolicDuration>(&static_cast<const SymbolicNode&>(node)); duration != nullptr)
            value = fixed(duration->position);
        else if (const auto* operation = std::get_if<SymbolicOperation>(&static_cast<const SymbolicNode&>(node)); operation != nullptr)
        {
            const auto left = number_of(nodes, operation->left);
            const auto right = number_of(nodes, operation->right);
            if (left.has_value() && right.has_value())
                value = formalism::apply(operation->operation, *left, *right);
        }
        if (value.has_value())
            node = SymbolicNumber { *value };
    }
}

/// Imports the expression at `node` of the pool `from` into the pool `to`, its operands first, and gives its node there:
/// each duration renamed by `duration(position)` (from `from`'s numbering of durations into `to`'s), each node of `from`
/// imported once (`copied`: from's size, `unassigned_node` where not yet), an equal node already in `to` from `first` on
/// reused. Not a copy of the record (urd::clone): what the expression refers to changes on the way.
template<typename Nodes, typename Duration>
SymbolicNodePosition import_expression(const Nodes& from,
                                       SymbolicNodePosition node,
                                       SymbolicNodes& to,
                                       std::size_t first,
                                       std::span<SymbolicNodePosition> copied,
                                       const Duration& duration)
{
    if (copied[node.value] != unassigned_node)
        return copied[node.value];
    auto copy = std::visit(
        [&]<typename Node>(const Node& part) -> SymbolicNode
        {
            if constexpr (std::same_as<Node, SymbolicNumber>)
                return part;
            else if constexpr (std::same_as<Node, SymbolicDuration>)
                return SymbolicDuration { duration(part.position) };
            else
                return SymbolicOperation { part.operation,
                                           import_expression(from, part.left, to, first, copied, duration),
                                           import_expression(from, part.right, to, first, copied, duration) };
        },
        static_cast<const SymbolicNode&>(from[node.value]));
    const auto kept = std::span(to).subspan(first);
    const auto same = std::ranges::find_if(kept, [&](const SymbolicNode& each) { return each == copy; });
    if (same == kept.end())
    {
        to.push_back(copy);
        copied[node.value] = SymbolicNodePosition(static_cast<SymbolicNodePosition::value_type>(to.size() - 1));
    }
    else
        copied[node.value] = SymbolicNodePosition(static_cast<SymbolicNodePosition::value_type>(first + static_cast<std::size_t>(same - kept.begin())));
    return copied[node.value];
}

/// The value of a fluent function term that depends on a duration not fixed yet: its expression, the node `node`. Its
/// numeric storage has no number for it (StateContext::has_value reads both); a number as soon as it does not depend on
/// one, then the numeric storage's.
struct SymbolicValue
{
    urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm;
    SymbolicNodePosition node;

    friend bool operator==(const SymbolicValue&, const SymbolicValue&) = default;

    static constexpr std::string_view name = "SymbolicValue";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"fterm", &SymbolicValue::fterm>, urd::field<"node", &SymbolicValue::node>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<SymbolicValue>(); }
};

/// A constraint a schedule of the state's plan meets: left comparator right, both nodes (a condition, a duration
/// constraint or an over-all condition over a value that depends on a duration not fixed yet).
struct SymbolicConstraint
{
    formalism::BooleanOperatorKind comparator = formalism::BooleanOperatorKind::Eq;
    SymbolicNodePosition left;
    SymbolicNodePosition right;

    friend bool operator==(const SymbolicConstraint&, const SymbolicConstraint&) = default;

    static constexpr std::string_view name = "SymbolicConstraint";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"comparator", &SymbolicConstraint::comparator>,
                           urd::field<"left", &SymbolicConstraint::left>,
                           urd::field<"right", &SymbolicConstraint::right>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<SymbolicConstraint>(); }
};

/// A timed conditional effect of an open durative action whose start part held when it started (and whose over-all part
/// has held since): the action by its start timepoint, the effect by its position in the temporal part's timed effects,
/// and the objects of the effect's variables, `count` of Timeline's enabled_objects from `first`. Its end applies it
/// where its end part holds.
struct EnabledEffect
{
    Timepoint start;
    TimedEffectPosition effect;
    std::uint32_t first = 0;
    std::uint32_t count = 0;

    friend bool operator==(const EnabledEffect&, const EnabledEffect&) = default;

    static constexpr std::string_view name = "EnabledEffect";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"start", &EnabledEffect::start>,
                           urd::field<"effect", &EnabledEffect::effect>,
                           urd::field<"first", &EnabledEffect::first>,
                           urd::field<"count", &EnabledEffect::count>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<EnabledEffect>(); }
};

}

#endif
