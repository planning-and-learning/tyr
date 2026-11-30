// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_HPP_

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/symbolic_cases.hpp"
#include "tyr/planning/successors/undecided.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// How a transition evaluates expressions that may read ?duration and values that depend on durations not fixed yet: it
/// reads the parent state's values and expression pool, and collects what the happening adds to them (values its effects
/// write, constraints its conditions commit) for its successor (write_into). Every value is a node of its pool, numbers
/// too (folded where an operation's operands are numbers): number_of says whether one is a number. Pooled: begin() keeps
/// the buffers.
class SymbolicScope
{
public:
    /// Starts evaluating in a state whose timeline is `parts`: nothing written or committed yet, no ?duration.
    void begin(const TimelineBuilder& parts);

    /// What ?duration reads from now on: the duration variable `variable`, its value `fixed` where its bounds fix it.
    void set_duration(DurationPosition variable, std::optional<ygg::float_t> fixed);

    /// Whether ?duration has a variable (the transition starts or ends a durative action, or monitors one).
    [[nodiscard]] bool has_duration() const noexcept { return m_duration.has_value(); }

    /// A number, as a node of its pool.
    [[nodiscard]] SymbolicNodePosition number(ygg::float_t value);

    /// The value of the node `node` where the durations it reads are fixed (a number node's at once); none otherwise.
    [[nodiscard]] std::optional<ygg::float_t> number_of(SymbolicNodePosition node) const;

    /// ?duration: its fixed value, or its variable (std::logic_error outside a durative action).
    SymbolicNodePosition duration();

    /// The value of the fluent function term `fterm` in the parent: its expression where it has one (a number where the
    /// durations it reads are fixed), `stored` (its numeric storage's) otherwise.
    [[nodiscard]] SymbolicNodePosition parent_value(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm, ygg::float_t stored);

    /// The operation on two values: a number where both are (folded), the other operand where one is the identity
    /// (x + 0, x - 0), a new node otherwise.
    SymbolicNodePosition apply(formalism::ArithmeticOperatorKind operation, SymbolicNodePosition left, SymbolicNodePosition right);

    /// What a numeric effect makes of `current` with `operand`.
    SymbolicNodePosition apply(formalism::NumericEffectOperatorKind operation, SymbolicNodePosition current, SymbolicNodePosition operand);

    /// Whether `left comparator right` holds: decided where both are numbers, as `undecided` says otherwise.
    bool apply(formalism::BooleanOperatorKind comparator, SymbolicNodePosition left, SymbolicNodePosition right, const Undecided& undecided);

    /// Its pool of expression nodes: the parent's, then those evaluation added.
    [[nodiscard]] const SymbolicNodes& nodes() const noexcept { return m_nodes; }

    /// The value of total-cost in the successor so far: the accumulator `accumulated` (its number part) and the pending
    /// part, which depends on durations not fixed yet (the parent's, as the happening's increases left it).
    [[nodiscard]] SymbolicNodePosition total_cost(ygg::float_t accumulated);

    /// Increases total-cost by `increment` (an effect on total-cost increases it: PDDL's action costs): a number into the
    /// accumulator `accumulated`, an expression into the pending part, so that a path's cost stays out of the state.
    void increase_total_cost(ygg::float_t& accumulated, SymbolicNodePosition increment);

    /// The value `fterm` has in the successor so far: what an effect of the happening wrote, its parent's value
    /// otherwise (`stored` its numeric value so far).
    [[nodiscard]] SymbolicNodePosition value(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm, ygg::float_t stored);

    /// Records the value an effect gives `fterm`: the number its numeric storage holds, none where it depends on a
    /// duration not fixed yet (its expression is written into the successor's temporal part: its value then).
    std::optional<ygg::float_t> write(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm, SymbolicNodePosition value);

    /// Whether the happening wrote a fluent value (a number or an expression): then the comparisons of its successor's
    /// values may differ from its parent's.
    [[nodiscard]] bool wrote() const noexcept { return !m_written.empty(); }

    /// Writes the expression pool, the values written and the constraints committed into a successor's temporal part (a
    /// copy of the parent's).
    void write_into(TimelineBuilder& parts) const;

    /// How far the scope is (its pool, the values written, the constraints committed), to go back to: a transition
    /// with several outcomes applies each from the same mark.
    struct Mark
    {
        std::size_t nodes = 0;
        std::size_t written = 0;
        std::size_t constraints = 0;
        std::optional<SymbolicNodePosition> pending_total_cost;
    };

    [[nodiscard]] Mark mark() const noexcept { return Mark { m_nodes.size(), m_written.size(), m_constraints.size(), m_pending_total_cost }; }

    void rewind(const Mark& mark);

private:
    SymbolicNodePosition push(SymbolicNode node);

    /// Whether `node` is an undefined value: a number that is NaN (a fluent with no value in the state), which makes a
    /// comparison reading it fail whatever the schedule.
    [[nodiscard]] bool undefined(SymbolicNodePosition node) const;

    /// A duration's value where its bounds (an open action's, or the network's between its start and end) fix it.
    [[nodiscard]] std::optional<ygg::float_t> fixed_duration(DurationPosition variable) const;

    const TimelineBuilder* m_parts = nullptr;
    std::optional<DurationPosition> m_duration;
    std::optional<ygg::float_t> m_fixed;
    SymbolicNodes m_nodes;
    /// The values the happening wrote: a node, or none (`written_number`: a number now).
    urd::Store<urd::sequence<SymbolicValue>> m_written;
    urd::Store<urd::sequence<SymbolicConstraint>> m_constraints;
    /// Total-cost's pending part in the successor so far (the parent's, as the happening's increases left it).
    std::optional<SymbolicNodePosition> m_pending_total_cost;
};

/// A value the scope's write() made a number again.
inline constexpr SymbolicNodePosition written_number = SymbolicNodePosition(std::numeric_limits<SymbolicNodePosition::value_type>::max());

}

#endif
