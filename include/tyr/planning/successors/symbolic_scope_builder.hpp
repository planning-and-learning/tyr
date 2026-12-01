// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_BUILDER_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_BUILDER_HPP_

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/symbolic_cases_builder.hpp"
#include "tyr/planning/successors/symbolic_scope_data.hpp"
#include "tyr/planning/successors/undecided.hpp"

#include <cstddef>
#include <limits>
#include <optional>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
/// A value a symbolic scope's write() made a number again.
inline constexpr SymbolicNodePosition written_number = SymbolicNodePosition(std::numeric_limits<SymbolicNodePosition::value_type>::max());
}

namespace urd
{
/// A symbolic scope being worked in (symbolic_scope_data.hpp): how a transition evaluates expressions that may read
/// ?duration and values that depend on durations not fixed yet. It reads its parent's timeline (each call that reads it
/// takes it) and collects what the happening adds for its successor (write_into). Every value is a node of its pool,
/// numbers too (folded where an operation's operands are numbers): number_of says whether one is a number. Pooled:
/// begin() empties it (urd::clear_fields), its buffers kept.
template<typename C>
struct builder<::tyr::planning::SymbolicScope, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::key<::tyr::planning::SymbolicScope> index;
    urd::built_t<urd::flat_optional<::tyr::planning::DurationPosition>, C> variable;
    urd::built_t<urd::flat_optional<ygg::float_t>, C> fixed;
    urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C> nodes;
    urd::built_t<urd::flat_vector<::tyr::planning::SymbolicValue>, C> written;
    urd::built_t<urd::flat_vector<::tyr::planning::SymbolicConstraint>, C> constraints;
    urd::built_t<urd::flat_optional<::tyr::planning::SymbolicNodePosition>, C> pending_total_cost;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// Starts evaluating in a state whose timeline is `parent`: its nodes and total-cost's pending part, nothing written
    /// or committed yet, no ?duration. Every call that reads the parent takes the same one.
    void begin(const urd::builder<::tyr::planning::Timeline, C>& parent);

    /// What ?duration reads from now on: the duration variable `position`, its value `value` where the transition's bounds
    /// fix it (the pool then reads that number), the parent's where its bounds fix it.
    void set_duration(const urd::builder<::tyr::planning::Timeline, C>& parent, ::tyr::planning::DurationPosition position, std::optional<ygg::float_t> value);

    /// Whether ?duration has a variable (the transition starts or ends a durative action, or monitors one).
    [[nodiscard]] bool has_duration() const noexcept { return variable.has_value(); }

    /// A number, as a node of its pool.
    [[nodiscard]] ::tyr::planning::SymbolicNodePosition number(ygg::float_t value);

    /// The number the node `node` is; none where it reads a duration not fixed yet.
    [[nodiscard]] std::optional<ygg::float_t> number_of(::tyr::planning::SymbolicNodePosition node) const;

    /// ?duration: its fixed value, or its variable (std::logic_error outside a durative action).
    ::tyr::planning::SymbolicNodePosition duration();

    /// The value of the fluent function term `fterm` in the parent: its expression where it has one, `stored` (its numeric
    /// storage's) otherwise.
    [[nodiscard]] ::tyr::planning::SymbolicNodePosition parent_value(const urd::builder<::tyr::planning::Timeline, C>& parent, urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>> fterm, ygg::float_t stored);

    /// The operation on two values: a number where both are (folded), the other operand where one is the identity
    /// (x + 0, x - 0), a new node otherwise.
    ::tyr::planning::SymbolicNodePosition
    apply(::tyr::formalism::ArithmeticOperatorKind operation, ::tyr::planning::SymbolicNodePosition left, ::tyr::planning::SymbolicNodePosition right);

    /// What a numeric effect makes of `current` with `operand`.
    ::tyr::planning::SymbolicNodePosition
    apply(::tyr::formalism::NumericEffectOperatorKind operation, ::tyr::planning::SymbolicNodePosition current, ::tyr::planning::SymbolicNodePosition operand);

    /// Whether `left comparator right` holds: decided where both are numbers, as `undecided` says otherwise.
    bool apply(::tyr::formalism::BooleanOperatorKind comparator,
               ::tyr::planning::SymbolicNodePosition left,
               ::tyr::planning::SymbolicNodePosition right,
               const ::tyr::planning::Undecided& undecided);

    /// The value of total-cost in the successor so far: the accumulator `accumulated` (its number part) and the pending
    /// part, which depends on durations not fixed yet (the parent's, as the happening's increases left it).
    [[nodiscard]] ::tyr::planning::SymbolicNodePosition total_cost(ygg::float_t accumulated);

    /// Increases total-cost by `increment` (an effect on total-cost increases it: PDDL's action costs): a number into the
    /// accumulator `accumulated`, an expression into the pending part, so that a path's cost stays out of the state.
    void increase_total_cost(ygg::float_t& accumulated, ::tyr::planning::SymbolicNodePosition increment);

    /// The value `fterm` has in the successor so far: what an effect of the happening wrote, its parent's value
    /// otherwise (`stored` its numeric value so far).
    [[nodiscard]] ::tyr::planning::SymbolicNodePosition value(const urd::builder<::tyr::planning::Timeline, C>& parent, urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>> fterm, ygg::float_t stored);

    /// Records the value an effect gives `fterm`: the number its numeric storage holds, none where it depends on a
    /// duration not fixed yet (its expression is written into the successor's temporal part: its value then).
    std::optional<ygg::float_t> write(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>> fterm, ::tyr::planning::SymbolicNodePosition value);

    /// Whether the happening wrote a fluent value (a number or an expression): then the comparisons of its successor's
    /// values may differ from its parent's.
    [[nodiscard]] bool wrote() const noexcept { return !written.empty(); }

    /// Writes the expression pool, the values written and the constraints committed into a successor's temporal part (a
    /// copy of the parent's).
    void write_into(urd::builder<::tyr::planning::Timeline, C>& successor) const;

    /// How far the scope is (its pool, the values written, the constraints committed), to go back to: a transition
    /// with several outcomes applies each from the same mark.
    struct Mark
    {
        std::size_t nodes = 0;
        std::size_t written = 0;
        std::size_t constraints = 0;
        std::optional<::tyr::planning::SymbolicNodePosition> pending_total_cost;
    };

    [[nodiscard]] Mark mark() const noexcept { return Mark { nodes.size(), written.size(), constraints.size(), pending_total_cost }; }

    void rewind(const Mark& mark);

private:
    ::tyr::planning::SymbolicNodePosition push(::tyr::planning::SymbolicNode node);

    /// Whether `node` is an undefined value: a number that is NaN (a fluent with no value in the state), which makes a
    /// comparison reading it fail whatever the schedule.
    [[nodiscard]] bool undefined(::tyr::planning::SymbolicNodePosition node) const;

public:
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variable", &builder::variable>,
                           urd::field<"fixed", &builder::fixed>,
                           urd::field<"nodes", &builder::nodes>,
                           urd::field<"written", &builder::written>,
                           urd::field<"constraints", &builder::constraints>,
                           urd::field<"pending_total_cost", &builder::pending_total_cost>> {};
    }
};
}  // namespace urd

#endif
