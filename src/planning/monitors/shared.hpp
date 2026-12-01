// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_MONITORS_SHARED_HPP_
#define TYR_SRC_PLANNING_MONITORS_SHARED_HPP_

#include "tyr/planning/monitors/monitor_program.hpp"

#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/grounder.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/binary_constraint_builder.hpp"
#include "tyr/formalism/planning/bounded_binary_constraint_builder.hpp"
#include "tyr/formalism/planning/bounded_constraint_builder.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_builder.hpp"
#include "tyr/formalism/planning/interval_constraint_builder.hpp"
#include "tyr/formalism/planning/monitor_view.hpp"
#include "tyr/formalism/planning/monitors/compilation.hpp"
#include "tyr/formalism/planning/multi_constraint_builder.hpp"
#include "tyr/formalism/planning/preference_constraint_builder.hpp"
#include "tyr/formalism/planning/quantified_constraint_builder.hpp"
#include "tyr/formalism/planning/state_constraint_builder.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/unary_constraint_builder.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/preference_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/monitors_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/programs/lifted/state_formula.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/applicability_lifted.hpp"
#include "tyr/planning/tasks/task_utils.hpp"
#include "tyr/planning/successors/symbolic_cases.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <boost/mp11/algorithm.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <mutex>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <urd/elements/children.hpp>
#include <utility>
#include <variant>
#include <vector>
#include <yggdrasil/core/buffers.hpp>
#include <yggdrasil/execution/declarations.hpp>

// The data the monitors share: formulas, windows, monitors, the shared program and a program's own state.
// Private to monitor_program.cpp (one translation unit, its anonymous namespace).

namespace tyr::planning
{

namespace
{

namespace f = formalism;

/// A formula over the state trajectory of a task of kind Kind: a constraint record (the task's, or the program's for one
/// it progressed).
template<TaskKind Kind>
using Formula = f::Constraint<Kind>;
using List = std::vector<std::uint32_t>;
/// Timepoints by position (the clock's anchors: anchor k's timepoint).
using Timepoints = std::vector<Timepoint>;
/// The anchors of terms (each term's slice of them, in the order its operators occur).
using Anchors = std::vector<Anchor>;
/// The anchor of an operator as written (a template's: no window open yet), and of an instance of it (its window
/// relative to the state); from 2 on, a window anchored at the timeline's anchor of that number.
inline constexpr Anchor written_anchor = Anchor(0);
inline constexpr Anchor instance_anchor = Anchor(1);

constexpr std::uint32_t no_slot = std::numeric_limits<std::uint32_t>::max();
constexpr ygg::float_t infinity = std::numeric_limits<ygg::float_t>::infinity();

/// Whether R is the record T<Kind, O> of a task of either kind.
template<typename R, template<typename, typename> typename T, typename O>
concept RecordOf = std::same_as<R, T<LiftedTag, O>> || std::same_as<R, T<GroundTag, O>>;

/// Whether R is a record of a formula over the state trajectory.
template<typename R>
concept ConstraintRecord = boost::mp11::mp_contains<f::ConstraintTypes<LiftedTag>, R>::value || boost::mp11::mp_contains<f::ConstraintTypes<GroundTag>, R>::value;

/// Whether R is a record of an operator over a window of time.
template<typename R>
concept TimedRecord = boost::mp11::mp_similar<R, f::BoundedConstraint<LiftedTag, f::WithinTag>>::value
                      || boost::mp11::mp_similar<R, f::IntervalConstraint<LiftedTag, f::OnceTag>>::value
                      || boost::mp11::mp_similar<R, f::IntervalBinaryConstraint<LiftedTag, f::UntilTag>>::value;

/// Whether R is a record of a past operator.
template<typename R>
concept PastRecord = RecordOf<R, f::UnaryConstraint, f::YesterdayTag> || RecordOf<R, f::UnaryConstraint, f::WeakYesterdayTag>
                     || RecordOf<R, f::IntervalConstraint, f::OnceTag> || RecordOf<R, f::IntervalConstraint, f::HistoricallyTag>
                     || RecordOf<R, f::IntervalBinaryConstraint, f::SinceTag> || RecordOf<R, f::IntervalBinaryConstraint, f::TriggersTag>;

/// Whether R is a record of a future operator over a window of time.
template<typename R>
concept FutureTimedRecord = TimedRecord<R> && !PastRecord<R>;

/// Whether an operator of a record R has an anchor in a formula's anchors: an operator over a window, yesterday and
/// weak-yesterday (a memory entry beside the operator), at-most-once (while its formula holds).
template<typename R>
concept AnchoredRecord = TimedRecord<R> || RecordOf<R, f::UnaryConstraint, f::YesterdayTag> || RecordOf<R, f::UnaryConstraint, f::WeakYesterdayTag>
                         || RecordOf<R, f::UnaryConstraint, f::AtMostOnceTag>;

/// Whether R is a record of a connective (no operator over time): what is below it is read at the position it is.
template<typename R>
concept ConnectiveRecord = boost::mp11::mp_similar<R, f::MultiConstraint<LiftedTag, f::AndTag>>::value
                           || boost::mp11::mp_similar<R, f::QuantifiedConstraint<LiftedTag, f::ForallTag>>::value || RecordOf<R, f::UnaryConstraint, f::NotTag>
                           || std::same_as<R, f::PreferenceConstraint<LiftedTag>> || std::same_as<R, f::PreferenceConstraint<GroundTag>>
                           || std::same_as<R, f::StateConstraint<LiftedTag>> || std::same_as<R, f::StateConstraint<GroundTag>>;

/// An operator's rule where its shape's template has it: whether it is an eventually (an occurrence of its right
/// operand) rather than an always (its dual), and whether it reads the past.
template<typename O>
constexpr bool eventually_v = std::same_as<O, f::SometimeTag> || std::same_as<O, f::WithinTag> || std::same_as<O, f::OnceTag>
                              || std::same_as<O, f::UntilTag> || std::same_as<O, f::SinceTag>;

template<typename O>
constexpr bool past_v = std::same_as<O, f::OnceTag> || std::same_as<O, f::HistoricallyTag> || std::same_as<O, f::SinceTag> || std::same_as<O, f::TriggersTag>;

/// The times an operator reads, relative to its anchor (a task with durative actions: a timepoint) or to the position it
/// is stepped at (a task without: shifted by one per state).
struct Window
{
    ygg::float_t lower = 0;
    ygg::float_t upper = infinity;
    bool lower_strict = false;
    bool upper_strict = false;
    Anchor anchor;

    [[nodiscard]] bool untimed() const noexcept { return lower == 0 && !lower_strict && upper == infinity; }
};

/// The window of a timed operator's record with anchor `anchor`: [0, bound] (within), (bound, infinity] (hold-after),
/// [lower, upper) (hold-during), [lower, upper] (the others).
template<typename R>
Window window_of(const urd::index_view<R, f::Repository>& view, Anchor anchor)
{
    if constexpr (RecordOf<R, f::BoundedConstraint, f::WithinTag>)
        return Window { 0, view.bound(), false, false, anchor };
    else if constexpr (RecordOf<R, f::BoundedConstraint, f::HoldAfterTag>)
        return Window { view.bound(), infinity, true, false, anchor };
    else if constexpr (RecordOf<R, f::IntervalConstraint, f::HoldDuringTag>)
        return Window { view.lower(), view.upper(), false, true, anchor };
    else
        return Window { view.lower(), view.upper(), false, false, anchor };
}

enum class Place : std::uint8_t
{
    BELOW,
    INSIDE,
    ABOVE,
};

/// Three-valued truth: whether a binding's formula can no longer hold (false), holds for good (true), or neither.
enum class Truth : std::uint8_t
{
    FALSE,
    UNKNOWN,
    TRUE,
};

/// Three-valued (Kleene) and: false if either is, true if both are, unknown otherwise.
inline Truth conjunction(Truth left, Truth right) { return std::min(left, right); }

/// Three-valued (Kleene) or: true if either is, false if both are, unknown otherwise.
inline Truth disjunction(Truth left, Truth right) { return std::max(left, right); }

/// A state formula of a lifted monitor whose bindings that hold make a binding of its quantifiers one to step on its own:
/// the head predicate of its rule in the state formula program (StateFormulaProgram), whose atoms in a state are those
/// bindings, and the positions they read (the monitor's free variables first, then its prefix slots).
struct Candidate
{
    urd::index<f::Predicate<f::DerivedTag>> predicate;
    std::vector<std::uint32_t> positions;
};

/// A monitor as a program steps it: its record (formalism::monitor::compile_monitors) and what the program reads of it,
/// its formula with the anchors of its operators (a window of a future operator not below another is read from the
/// origin, 1, in a task with durative actions), and the candidates of its state formulas (none for one without a
/// quantifier prefix, as a ground one).
template<TaskKind Kind>
struct Monitor
{
    f::MonitorView<Kind> record;
    Formula<Kind> initial;
    Anchors anchors;
    std::vector<Candidate> candidates;
    /// Whether each slot of its quantifier prefix is universal: its record's, copied once (a record's view reads that
    /// member by value, a copy per call).
    std::vector<std::uint8_t> prefix;

    [[nodiscard]] std::span<const std::uint8_t> universal() const { return prefix; }
    /// Its free variables (an action's parameters for its precondition preferences): bound before its prefix.
    [[nodiscard]] std::size_t free() const { return record.width(); }
    /// The slots of its quantifier prefix.
    [[nodiscard]] std::size_t slots() const { return prefix.size(); }
    [[nodiscard]] bool soft() const { return record.preference().has_value(); }
};

/// What the task's program and its workers share: the monitors and the repository of their formulas (the task's: the
/// compiled and progressed ones inserted there, under its stores' locks, as the search's ground records are; the state
/// symbol repository nests it, so that a state's entries resolve them).
template<TaskKind Kind>
struct Shared
{
    bool temporal = false;
    bool precondition_preferences = false;
    std::vector<Monitor<Kind>> monitors;
    /// The objects a quantifier ranges over: the domain's constants and the task's objects.
    std::vector<urd::index<f::Object>> objects;
    /// A preference's position among the task's.
    std::map<urd::index<f::Preference>, std::uint32_t> preference_positions;
    TaskPtr<Kind> task;
    /// The task's FDR context: a lifted state formula's fluent literals are read through it.
    f::FDRContextPtr fdr;
    std::shared_ptr<f::Repository> repository;
    /// The program of the state formulas of the lifted monitors with a prefix (none in a ground task).
    std::unique_ptr<StateFormulaProgram> program;
    /// The monitors of each lifted action's precondition preferences, over its parameters (a durative action's at its end
    /// apart: `true`).
    std::map<std::pair<urd::index<f::ActionVariant<LiftedTag>>, bool>, std::vector<Monitor<Kind>>> action_monitors;
    /// The constants: the empty conjunction and the empty disjunction.
    Formula<Kind> top;
    Formula<Kind> bottom;
};

/// A formula with the anchors of its operators that have one (AnchoredRecord), `count` of a step's anchors from `first`
/// in the order they occur in it (preorder, operands in order): 0 an operator as written, 1 an instance of it (its window
/// relative to the state, or the origin's; a memory entry beside it; at-most-once while its formula holds), k >= 2 a
/// window anchored at the temporal network's anchor k.
template<TaskKind Kind>
struct Term
{
    Formula<Kind> formula;
    std::uint32_t first = 0;
    std::uint32_t count = 0;
};

/// A formula through a state: the formula left to hold from the next position on (`now`), and the formula with its past
/// operators' memory through the state (`kept`: what a template under a future operator spawns from).
template<TaskKind Kind>
struct Advanced
{
    Term<Kind> now;
    Term<Kind> kept;
};

}

/// A binding's value: its objects and what its formula gives.
template<typename Value>
struct Valued
{
    std::span<const std::uint32_t> binding;
    Value value;
};

/// The buffers a monitor program draws (ygg::Buffers): its own types next to the lists, copies of a temporal network and
/// the case lists a check works on.
template<TaskKind Kind>
using MonitorBuffers = ygg::Buffers<List,
                                    Timepoints,
                                    Anchors,
                                    std::vector<std::uint8_t>,
                                    std::vector<urd::handle<std::vector<std::uint8_t>>>,
                                    std::vector<Term<Kind>>,
                                    std::vector<Monitor<Kind>>,
                                    std::vector<f::ConstraintView<Kind>>,
                                    std::vector<Valued<Truth>>,
                                    std::vector<Valued<Term<Kind>>>,
                                    urd::flat_vector<urd::index<f::Object>>,
                                    MonitorsBuilder<Kind>,
                                    SymbolicCases,
                                    TemporalNetworkBuilder>;

/// A program's own state (the task's, or a worker's): the monitors it shares, its builder storage (what it draws its
/// records from), its buffers, the lock its callers take, and its execution context and workspace of the state formula
/// program (as an axiom evaluator's of its program).
template<TaskKind Kind>
struct MonitorProgram<Kind>::Impl
{
    std::shared_ptr<const Shared<Kind>> shared;
    f::Builder builders;
    MonitorBuffers<Kind> buffers;
    std::mutex lock;
    /// What its state formula program runs on (the shared program's; none without one).
    ygg::ExecutionContextPtr execution_context;
    std::unique_ptr<datalog::ProgramWorkspace<LiftedTag>> workspace;
};

}

#endif
