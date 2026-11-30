// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_SCOPE_HPP_

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/symbolic_cases.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// The value of an expression in a state: a number, or the node of the scope's expression pool it is (a value that
/// depends on a duration not fixed yet).
struct SymbolicTerm
{
    bool constant = true;
    ygg::float_t value = 0;
    SymbolicNodePosition node;
};

/// What evaluating a numeric constraint over a value that depends on a duration not fixed yet does.
enum class SymbolicMode : std::uint8_t
{
    /// Records it as a constraint of the successor (a condition or duration constraint the happening requires): it holds
    /// if some schedule meets it.
    COMMIT,
    /// Takes it as holding: the state records it already (an over-all condition its happenings committed).
    ASSUME,
    /// Decides it as the transition's case says (SymbolicCases): its side recorded as a constraint of the successor (the
    /// constraint, or its negation). Whether it holds is a choice of the schedule (a conditional effect's condition, an
    /// axiom's): each side is a case of the transition.
    SPLIT,
};

/// An expression over the durations of a state (its DURATION nodes name them by their position in the state's
/// temporal part): its nodes, each operand before its operation, the expression the node at `root`. A number where it
/// reads no duration.
struct SymbolicExpression
{
    SymbolicNodes nodes;
    SymbolicNodePosition root;

    /// The expression at `node` of a pool of nodes.
    static SymbolicExpression of(const SymbolicNodes& pool, SymbolicNodePosition node);

    /// A number.
    static SymbolicExpression constant(ygg::float_t value);

    /// Its value where it reads no duration.
    [[nodiscard]] std::optional<ygg::float_t> number() const;

    /// Written as PDDL writes an expression: ?d<k> the duration at position k.
    [[nodiscard]] std::string str() const;

    friend bool operator==(const SymbolicExpression&, const SymbolicExpression&) = default;

    static constexpr std::string_view name = "SymbolicExpression";

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"nodes", &SymbolicExpression::nodes>, urd::field<"root", &SymbolicExpression::root>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// How a transition evaluates expressions that may read ?duration and values that depend on durations not fixed yet: it
/// reads the parent state's values and expression pool, and collects what the happening adds to them (values its effects
/// write, constraints its conditions commit) for its successor (write_into). Pooled: begin() keeps the buffers.
class SymbolicScope
{
public:
    /// Starts evaluating in a state whose timeline is `parts`: nothing written or committed yet, no ?duration.
    void begin(const TimelineBuilder& parts, SymbolicMode mode);

    [[nodiscard]] SymbolicMode mode() const noexcept { return m_mode; }

    void set_mode(SymbolicMode mode) noexcept { m_mode = mode; }

    /// What ?duration reads from now on: the duration variable `variable`, its value `fixed` where its bounds fix it.
    void set_duration(DurationPosition variable, std::optional<ygg::float_t> fixed);

    /// Whether ?duration has a variable (the transition starts or ends a durative action, or monitors one).
    [[nodiscard]] bool has_duration() const noexcept { return m_duration.has_value(); }

    /// ?duration: its fixed value, or its variable (std::logic_error outside a durative action).
    SymbolicTerm duration();

    /// The value of the fluent function term `fterm` in the parent: its expression where it has one (a number where the
    /// durations it reads are fixed), `number` (its numeric storage's) otherwise.
    [[nodiscard]] SymbolicTerm fluent(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm, ygg::float_t number);

    /// The operation on two values: a number where both are, a new node otherwise.
    SymbolicTerm arithmetic(formalism::ArithmeticOperatorKind operation, SymbolicTerm left, SymbolicTerm right);

    /// What a numeric effect makes of `current` with `operand`.
    SymbolicTerm apply(formalism::NumericEffectOperatorKind operation, SymbolicTerm current, SymbolicTerm operand);

    /// Whether `left comparator right` holds: decided where both are numbers, as the mode says otherwise.
    bool holds(formalism::BooleanOperatorKind comparator, SymbolicTerm left, SymbolicTerm right);

    /// Records `left comparator right` as a constraint of the successor (decided at once where both are numbers: whether
    /// it holds).
    bool commit(formalism::BooleanOperatorKind comparator, SymbolicTerm left, SymbolicTerm right);

    /// Its pool of expression nodes: the parent's, then those evaluation added.
    [[nodiscard]] const SymbolicNodes& nodes() const noexcept { return m_nodes; }

    /// The cases SPLIT decides through (the transition's: SymbolicCases).
    void set_cases(SymbolicCases* cases) noexcept { m_cases = cases; }

    /// The value of total-cost in the successor so far: `number` (its accumulator's)
    /// and the part that depends on durations not fixed yet (what the happening wrote, its parent's otherwise).
    [[nodiscard]] SymbolicTerm total_cost(ygg::float_t number);

    /// Applies an effect on total-cost (`operation` by `operand`), its accumulator `number`: a number increment to
    /// the accumulator, one that depends on durations not fixed yet to its part that does (any other operation to the
    /// whole value: a number into the accumulator, an expression into that part, the accumulator then 0).
    void accumulate(formalism::NumericEffectOperatorKind operation, ygg::float_t& number, SymbolicTerm operand);

    /// The value `fterm` has in the successor so far: what an effect of the happening wrote, its parent's value
    /// otherwise (`number` its numeric value so far).
    [[nodiscard]] SymbolicTerm current(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm, ygg::float_t number);

    /// Records the value an effect gives `fterm`: the number its numeric storage holds, none where it depends on a
    /// duration not fixed yet (its expression is written into the successor's temporal part: its value then).
    std::optional<ygg::float_t> write(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm, SymbolicTerm value);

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
        std::optional<SymbolicNodePosition> total_cost;
    };

    [[nodiscard]] Mark mark() const noexcept { return Mark { m_nodes.size(), m_written.size(), m_constraints.size(), m_total_cost }; }

    void rewind(const Mark& mark);

private:
    [[nodiscard]] std::optional<ygg::float_t> number_of(SymbolicNodePosition node) const;

    SymbolicNodePosition push(SymbolicNode node);

    SymbolicNodePosition node_of(SymbolicTerm term);

    /// A duration's value where its bounds (an open action's, or the network's between its start and end) fix it.
    [[nodiscard]] std::optional<ygg::float_t> fixed_duration(DurationPosition variable) const;

    const TimelineBuilder* m_parts = nullptr;
    SymbolicMode m_mode = SymbolicMode::COMMIT;
    std::optional<DurationPosition> m_duration;
    std::optional<ygg::float_t> m_fixed;
    SymbolicNodes m_nodes;
    /// The values the happening wrote: a node, or none (`written_number`: a number now).
    urd::Store<urd::sequence<SymbolicValue>> m_written;
    urd::Store<urd::sequence<SymbolicConstraint>> m_constraints;
    /// What the happening wrote of total-cost's pending part: a node, written_number (its accumulator holds all of it), or
    /// nothing (it wrote none: the parent's stands).
    std::optional<SymbolicNodePosition> m_total_cost;
    SymbolicCases* m_cases = nullptr;
};

/// A value the scope's write() made a number again.
inline constexpr SymbolicNodePosition written_number = SymbolicNodePosition(std::numeric_limits<SymbolicNodePosition::value_type>::max());

}

#endif
