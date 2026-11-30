// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_HPP_

#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// The value of an expression in a state: a number, or the node of the scope's expression pool it is (a value that
/// depends on a duration not fixed yet).
struct SymbolicTerm
{
    bool constant = true;
    ygg::float_t value = 0;
    std::uint32_t node = 0;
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

/// The comparison that holds exactly where `comparator` does not (as tyr decides comparisons: within its tolerance).
formalism::BooleanOperatorKind negated(formalism::BooleanOperatorKind comparator);

/// The case of a transition: which side each condition over a value that depends on a duration not fixed yet takes
/// (SymbolicMode::SPLIT). The k-th condition the transition decides takes the case's k-th side (1: it holds; none past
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
    bool decide(formalism::BooleanOperatorKind comparator, const urd::Store<urd::sequence<SymbolicNode>>& nodes, std::uint32_t left, std::uint32_t right);

    /// The side of a condition on time (a monitor's: t_j - t_i ≤ bound, or which other condition `key` names): the side
    /// an equal one took in the transition, or the case's next side. The outcomes of one transition share its sides: the
    /// schedule is one, whatever nature picks.
    bool decide(std::uint32_t i, std::uint32_t j, ygg::float_t bound, bool strict);

private:
    /// Appends the expression at `node` to `out`, its operands first, each operand named by its position from `first`.
    static void
    flatten(const urd::Store<urd::sequence<SymbolicNode>>& nodes, std::uint32_t node, urd::Store<urd::sequence<SymbolicNode>>& out, std::size_t first);

    /// A decided comparison: its expressions' nodes in m_decisions_nodes ([first, middle) its left side, [middle, last)
    /// its right side), and its side.
    struct Decision
    {
        formalism::BooleanOperatorKind comparator;
        std::size_t first;
        std::size_t middle;
        std::size_t last;
        bool holds;
    };

    /// A decided condition on time and its side.
    struct TimeDecision
    {
        std::uint32_t i;
        std::uint32_t j;
        ygg::float_t bound;
        bool strict;
        bool holds;
    };

    std::vector<std::uint8_t> m_sides;
    std::size_t m_decided = 0;
    std::vector<TimeDecision> m_time_decisions;
    std::vector<Decision> m_decisions;
    urd::Store<urd::sequence<SymbolicNode>> m_decision_nodes;
    urd::Store<urd::sequence<SymbolicNode>> m_scratch;
};

/// An expression over the durations of a state (its DURATION nodes name them by their position in the state's
/// temporal part): its nodes, each operand before its operation, the expression the node at `root`. A number where it
/// reads no duration.
struct SymbolicExpression
{
    urd::Store<urd::sequence<SymbolicNode>> nodes;
    std::uint32_t root = 0;

    /// The expression at `node` of a pool of nodes.
    static SymbolicExpression of(const urd::Store<urd::sequence<SymbolicNode>>& pool, std::uint32_t node);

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
    /// Starts evaluating in a state whose temporal part is `parts`: nothing written or committed yet, no ?duration.
    void begin(const TemporalParts& parts, SymbolicMode mode);

    [[nodiscard]] SymbolicMode mode() const noexcept { return m_mode; }

    void set_mode(SymbolicMode mode) noexcept { m_mode = mode; }

    /// What ?duration reads from now on: the duration variable `variable`, its value `fixed` where its bounds fix it.
    void set_duration(std::uint32_t variable, std::optional<ygg::float_t> fixed);

    /// Whether ?duration has a variable (the transition starts or ends a durative action, or monitors one).
    [[nodiscard]] bool has_duration() const noexcept { return m_duration.has_value(); }

    /// ?duration: its fixed value, or its variable (std::logic_error outside a durative action).
    SymbolicTerm duration();

    /// The value of the fluent function term `fterm` in the parent: its expression where it has one (a number where the
    /// durations it reads are fixed), `number` (its numeric storage's) otherwise.
    [[nodiscard]] SymbolicTerm fluent(std::uint32_t fterm, ygg::float_t number);

    /// The operation on two values: a number where both are, a new node otherwise.
    SymbolicTerm combine(SymbolicKind kind, SymbolicTerm left, SymbolicTerm right);

    SymbolicTerm arithmetic(formalism::ArithmeticOperatorKind operation, SymbolicTerm left, SymbolicTerm right);

    /// What a numeric effect makes of `current` with `operand`.
    SymbolicTerm apply(formalism::NumericEffectOperatorKind operation, SymbolicTerm current, SymbolicTerm operand);

    /// Whether `left comparator right` holds: decided where both are numbers, as the mode says otherwise.
    bool holds(formalism::BooleanOperatorKind comparator, SymbolicTerm left, SymbolicTerm right);

    /// Records `left comparator right` as a constraint of the successor (decided at once where both are numbers: whether
    /// it holds).
    bool commit(formalism::BooleanOperatorKind comparator, SymbolicTerm left, SymbolicTerm right);

    /// Its pool of expression nodes: the parent's, then those evaluation added.
    [[nodiscard]] const urd::Store<urd::sequence<SymbolicNode>>& nodes() const noexcept { return m_nodes; }

    /// The cases SPLIT decides through (the transition's: SymbolicCases).
    void set_cases(SymbolicCases* cases) noexcept { m_cases = cases; }

    /// The value of the auxiliary function term `fterm` (total-cost) in the successor so far: `number` (its accumulator's)
    /// and the part that depends on durations not fixed yet (what the happening wrote, its parent's otherwise).
    [[nodiscard]] SymbolicTerm auxiliary(std::uint32_t fterm, ygg::float_t number);

    /// Applies an auxiliary effect (`operation` by `operand`) to `fterm`, its accumulator `number`: a number increment to
    /// the accumulator, one that depends on durations not fixed yet to its part that does (any other operation to the
    /// whole value: a number into the accumulator, an expression into that part, the accumulator then 0).
    void accumulate(std::uint32_t fterm, formalism::NumericEffectOperatorKind operation, ygg::float_t& number, SymbolicTerm operand);

    /// The value `fterm` has in the successor so far: what an effect of the happening wrote, its parent's value
    /// otherwise (`number` its numeric value so far).
    [[nodiscard]] SymbolicTerm current(std::uint32_t fterm, ygg::float_t number);

    /// Records the value an effect gives `fterm`: the number its numeric storage holds, none where it depends on a
    /// duration not fixed yet (its expression is written into the successor's temporal part: its value then).
    std::optional<ygg::float_t> write(std::uint32_t fterm, SymbolicTerm value);

    /// Whether the happening wrote a fluent value (a number or an expression): then the comparisons of its successor's
    /// values may differ from its parent's.
    [[nodiscard]] bool wrote() const noexcept { return !m_written.empty(); }

    /// Writes the expression pool, the values written and the constraints committed into a successor's temporal part (a
    /// copy of the parent's).
    void write_into(TemporalParts& parts) const;

    /// How far the scope is (its pool, the values written, the constraints committed), to go back to: a transition
    /// with several outcomes applies each from the same mark.
    struct Mark
    {
        std::size_t nodes = 0;
        std::size_t written = 0;
        std::size_t constraints = 0;
        std::size_t auxiliary = 0;
    };

    [[nodiscard]] Mark mark() const noexcept { return Mark { m_nodes.size(), m_written.size(), m_constraints.size(), m_auxiliary.size() }; }

    void rewind(const Mark& mark);

private:
    [[nodiscard]] std::optional<ygg::float_t> number_of(std::uint32_t node) const;

    std::uint32_t push(SymbolicNode node);

    std::uint32_t node_of(SymbolicTerm term);

    /// A duration's value where its bounds (an open action's, or the network's between its start and end) fix it.
    [[nodiscard]] std::optional<ygg::float_t> fixed_duration(std::uint32_t variable) const;

    const TemporalParts* m_parts = nullptr;
    SymbolicMode m_mode = SymbolicMode::COMMIT;
    std::optional<std::uint32_t> m_duration;
    std::optional<ygg::float_t> m_fixed;
    urd::Store<urd::sequence<SymbolicNode>> m_nodes;
    /// The values the happening wrote: a node, or none (`written_number`: a number now).
    urd::Store<urd::sequence<SymbolicValue>> m_written;
    urd::Store<urd::sequence<SymbolicConstraint>> m_constraints;
    /// The auxiliary values the happening wrote: a node, or none (`written_number`: its accumulator holds all of it).
    urd::Store<urd::sequence<SymbolicValue>> m_auxiliary;
    SymbolicCases* m_cases = nullptr;
};

/// A value the scope's write() made a number again.
inline constexpr std::uint32_t written_number = std::numeric_limits<std::uint32_t>::max();

/// Folds the constraints of `parts` that read at most one duration linearly into its temporal network (a duration's
/// bounds, an open action's or the network's between its start and end: exact) and drops those decided; false if that
/// makes `parts` inconsistent. What remains (nonlinear, or over several durations) is the solver's.
[[nodiscard]] bool fold_symbolic_constraints(TemporalParts& parts);

/// Moves the auxiliary values of `parts` that durations fixed since make numbers (their bounds, or the network's) into
/// `total_cost`, the accumulator of the successor whose temporal part it is.
void settle_auxiliary_values(TemporalParts& parts, ygg::float_t& total_cost);

/// The value of the node `node` of `parts` (a state's temporal part) where the durations it reads are fixed.
[[nodiscard]] std::optional<ygg::float_t> number_of(const TemporalParts& parts, std::uint32_t node);

class SymbolicSolver;

/// Values of the symbolic values of `parts` (by position in parts.values) at one schedule meeting it: each duration
/// within its bounds where its constraints folded into them, the solver's model where constraints are left. A state
/// whose constraints decide every comparison over its values (an axiom's: SymbolicMode::SPLIT) gives every comparison
/// its side at it. None where no schedule meets it.
[[nodiscard]] std::optional<std::vector<ygg::float_t>> symbolic_witness(const TemporalParts& parts, SymbolicSolver& solver);

/// What the happenings of a temporal plan require of their times, recorded while it is replayed (each step's
/// temporal part before the stepper projects it: its network, durations, open actions' bounds and constraints), as one
/// temporal part over all happenings: the origin 0, then each happening after the plan's start in turn (and the
/// timepoints of the start state's frontier). Its schedule (solve) gives each happening a time.
class ScheduleRecorder
{
public:
    /// Starts at a state whose temporal part is `parts`.
    void begin(const TemporalParts& parts);

    /// What `parts` requires (a step's, its new happening's timepoint the network's last; or the final state's with the
    /// goal's constraints): its network's bounds, its durations and their bounds, its constraints.
    void record(const TemporalParts& parts);

    /// The frontier after the stepper projected it: `kept` its timepoints kept, in their new order.
    void project(std::span<const std::size_t> kept);

    /// The plan's schedule: each happening's time (index: its timepoint, the start's frontier first), each duration's
    /// value by its start's timepoint (NaN where its action did not end), and each duration variable's value (by its
    /// position among the recorded durations). From the network's earliest times where no constraint over durations is
    /// left and nothing is optimized, the solver's model otherwise; with an objective (an expression of copy_expression),
    /// one minimizing it where the solver decides that exactly (`optimal`: linear constraints and objective, its optimum
    /// attained), any schedule meeting the plan otherwise. std::invalid_argument where none exists.
    struct Schedule
    {
        std::vector<ygg::float_t> times;
        std::vector<ygg::float_t> durations;
        std::vector<ygg::float_t> variables;
        bool optimal = true;
    };

    /// What a schedule minimizes: the expression at `node` (copy_expression's), negated where `minimize` is false.
    struct Objective
    {
        std::uint32_t node = 0;
        bool minimize = true;
    };

    [[nodiscard]] Schedule solve(SymbolicSolver& solver, std::optional<Objective> objective = std::nullopt) const;

    /// The expression at `node` of `parts` (a recorded step's or the final state's temporal part, its durations named by
    /// their frontier's timepoints as recorded last), as a node of the recording.
    std::uint32_t copy_expression(const TemporalParts& parts, std::uint32_t node);

    /// A number, as a node of the recording.
    std::uint32_t constant(ygg::float_t value);

    /// The value of a node of the recording at `schedule`.
    [[nodiscard]] ygg::float_t value_at(const Schedule& schedule, std::uint32_t node) const;

    /// The global timepoint of the frontier's timepoint `local` (its happening).
    [[nodiscard]] std::uint32_t global(std::size_t local) const { return m_global.at(local); }

private:
    std::uint32_t duration_of(std::uint32_t start);

    std::uint32_t copy_node(const TemporalParts& parts, std::uint32_t node, std::vector<std::uint32_t>& copied);

    TemporalParts m_parts;
    std::vector<std::uint32_t> m_global;
    bool m_consistent = true;
};

/// How long a solver's check may take unless set otherwise (SymbolicSolver::set_timeout): 10 s.
inline constexpr std::chrono::milliseconds default_solver_timeout { 10000 };

/// The solver gave no answer (its timeout passed, or nonlinear real arithmetic beyond what it decides): whether the state
/// is consistent is not known. Reported, never taken as either answer.
class SolverUnknown : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// Checks whether some schedule meets a state's temporal network, duration bounds and constraints over durations
/// (nonlinear real arithmetic, Z3). One context and solver per object, reset between checks (Z3's incremental mode, which
/// push and pop select, decides less of nonlinear real arithmetic); an object is one worker's (not thread-safe).
class SymbolicSolver
{
public:
    SymbolicSolver();
    ~SymbolicSolver();
    SymbolicSolver(SymbolicSolver&&) noexcept;
    SymbolicSolver& operator=(SymbolicSolver&&) noexcept;
    SymbolicSolver(const SymbolicSolver&) = delete;
    SymbolicSolver& operator=(const SymbolicSolver&) = delete;

    /// How long a check may take before it reports SolverUnknown.
    [[nodiscard]] std::chrono::milliseconds timeout() const noexcept;

    void set_timeout(std::chrono::milliseconds timeout) noexcept;

    /// Whether some schedule meets `parts` (a state's temporal part whose constraints the stepper folded): its network's
    /// bounds, its open actions' duration bounds, a duration t_end - t_start once its action ended, a divisor nonzero, and
    /// its constraints. SolverUnknown where the solver gives no answer within the timeout.
    [[nodiscard]] bool satisfiable(const TemporalParts& parts);

    /// A schedule: each timepoint's time (the origin's 0), each duration variable's value (by its position in
    /// parts.durations), and whether it minimizes the objective it was asked for (true without one).
    struct Model
    {
        std::vector<ygg::float_t> times;
        std::vector<ygg::float_t> durations;
        bool optimal = true;
    };

    /// A schedule meeting `parts` as satisfiable() checks it, from the solver's model; none where no schedule meets it
    /// (SolverUnknown as satisfiable()).
    [[nodiscard]] std::optional<Model> schedule(const TemporalParts& parts);

    /// A schedule meeting `parts` that minimizes the node `objective` of parts.nodes (its negation where `minimize` is
    /// false): where the constraints and the objective are linear, Z3's Optimize over them exactly (optimal where it
    /// attains a finite optimum); schedule()'s otherwise, not optimal.
    [[nodiscard]] std::optional<Model> optimize(const TemporalParts& parts, std::uint32_t objective, bool minimize);

    /// How many checks it ran and how long they took together (a check's cost: their quotient).
    [[nodiscard]] std::size_t checks() const noexcept;

    [[nodiscard]] std::chrono::nanoseconds check_time() const noexcept;

private:
    struct Impl;

    Impl& impl();

    std::unique_ptr<Impl> m_impl;
    std::chrono::milliseconds m_timeout { default_solver_timeout };
};

}

#endif
