// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_DECLARATIONS_HPP_
#define TYR_PLANNING_DECLARATIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <concepts>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <urd/elements/builder.hpp>
#include <urd/elements/child_view.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/handle.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/unsigned_integer.hpp>
#include <yggdrasil/execution/declarations.hpp>

namespace tyr::planning
{

struct Worker
{
    static constexpr std::string_view name = "Worker";
};

struct SequentialSearch
{
};

struct ParallelSearch
{
};

template<typename T>
concept SearchKind = std::same_as<T, SequentialSearch> || std::same_as<T, ParallelSearch>;

template<SearchKind Search>
struct PlanReconstructionPolicy;

template<TaskKind Kind>
class Task;

class MonitorProgram;

/// The tags of a state's storages, values its record holds (state_data.hpp): its fluent facts, its derived atoms and its
/// numeric values. A storage's record holds it packed, its builder unpacked (state_storage.hpp).
template<TaskKind Kind>
struct FactStorage
{
    static constexpr std::string_view name = "FactStorage";
    /// A state's storage: stored in a pool of its state repository (StateStorageKind).
    static constexpr bool state_storage = true;
};

template<TaskKind Kind>
struct AtomStorage
{
    static constexpr std::string_view name = "AtomStorage";
    /// A state's storage: stored in a pool of its state repository (StateStorageKind).
    static constexpr bool state_storage = true;
};

template<TaskKind Kind>
struct NumericStorage
{
    static constexpr std::string_view name = "NumericStorage";
    /// A state's storage: stored in a pool of its state repository (StateStorageKind).
    static constexpr bool state_storage = true;
};

/// Positions within a state's timeline and monitors, and within what they refer to, each a number of its own type
/// (ygg::UnsignedInteger: no index, nothing resolves it), so that what a number counts is in its type.
/// A timepoint of a timeline's temporal network (0: the origin).
struct Timepoint : ygg::UnsignedInteger<Timepoint>
{
    using UnsignedInteger::UnsignedInteger;
};

/// A duration variable, by its position in a timeline's durations.
struct DurationPosition : ygg::UnsignedInteger<DurationPosition>
{
    using UnsignedInteger::UnsignedInteger;
};

/// An expression node, by its position in a timeline's nodes (each after its operands).
struct SymbolicNodePosition : ygg::UnsignedInteger<SymbolicNodePosition>
{
    using UnsignedInteger::UnsignedInteger;
};

/// A monitor window's anchor, by its number (0: an operator as written, 1: an instance of it, k >= 2: a window
/// anchored at the timeline's anchor k).
struct Anchor : ygg::UnsignedInteger<Anchor>
{
    using UnsignedInteger::UnsignedInteger;
};

/// A monitor of a task's monitor program, by its position.
struct MonitorPosition : ygg::UnsignedInteger<MonitorPosition>
{
    using UnsignedInteger::UnsignedInteger;
};

/// A precondition preference of a task, by its position among its preferences.
struct PreferencePosition : ygg::UnsignedInteger<PreferencePosition>
{
    using UnsignedInteger::UnsignedInteger;
};

/// A timed conditional effect of a durative action, by its position among its timed effects.
struct TimedEffectPosition : ygg::UnsignedInteger<TimedEffectPosition>
{
    using UnsignedInteger::UnsignedInteger;
};

/// A timed initial literal of a task, by its position among its timed literals (listed by time).
struct TimedLiteralPosition : ygg::UnsignedInteger<TimedLiteralPosition>
{
    using UnsignedInteger::UnsignedInteger;
};

/// A state's timeline (temporal planning; empty otherwise): its open durative actions, the frontier a new happening is
/// ordered after, the minimal temporal network over them, and the values and constraints over durations not fixed yet. A
/// record of its state symbol repository, shared by the states whose timelines are equal: a state holds its key.
struct Timeline
{
    static constexpr std::string_view name = "Timeline";
};

/// The minimal temporal network of a timeline, held in place in it (timeline_data.hpp).
struct TemporalNetwork
{
    static constexpr std::string_view name = "TemporalNetwork";
};

/// The frontier of a timeline, held in place in it: the timepoints a new happening is ordered after.
struct Frontier
{
    static constexpr std::string_view name = "Frontier";
};

/// A state's monitors: the formulas over the state trajectory its plan has left to meet, and its precondition
/// preferences' violations (PDDL 3; empty otherwise). A record of its state symbol repository, as a timeline is.
struct Monitors
{
    static constexpr std::string_view name = "Monitors";
};

/// How a transition evaluates expressions that may read ?duration and values that depend on durations not fixed yet:
/// what the happening adds to its parent's timeline (expression nodes, values written, constraints committed). A record
/// of its state symbol repository that is never interned: its builders are checked out of a state repository's builder
/// storage, or held by a worker (symbolic_scope_builder.hpp).
struct SymbolicScope
{
    static constexpr std::string_view name = "SymbolicScope";
};

/// The case a transition is applied in: the side each condition over a value that depends on a duration not fixed yet
/// takes, and the conditions it decided (equal ones take the same side). A record of its state symbol repository that is
/// never interned, as a symbolic scope (symbolic_cases_builder.hpp).
struct SymbolicCases
{
    static constexpr std::string_view name = "SymbolicCases";
};

/// What the happenings of a temporal plan require of their times, recorded while it is replayed, as one timeline over all
/// of them: the origin 0, then each happening after the plan's start in turn. A record of its state symbol repository
/// that is never interned, as a symbolic scope (schedule_recorder_builder.hpp).
struct ScheduleRecorder
{
    static constexpr std::string_view name = "ScheduleRecorder";
};

/// The repository of what a state holds that does not depend on its task's kind (its timeline, its monitors), nested in
/// its state repository, over the task's formalism repository (state_symbol_repository.hpp).
class StateSymbolRepository;

/// The builders of a timeline, its network and frontier, and monitors: read through the state symbol repository.
using TimelineBuilder = urd::builder<Timeline, StateSymbolRepository>;
using TemporalNetworkBuilder = urd::builder<TemporalNetwork, StateSymbolRepository>;
using FrontierBuilder = urd::builder<Frontier, StateSymbolRepository>;
using MonitorsBuilder = urd::builder<Monitors, StateSymbolRepository>;
using SymbolicScopeBuilder = urd::builder<SymbolicScope, StateSymbolRepository>;
using SymbolicCasesBuilder = urd::builder<SymbolicCases, StateSymbolRepository>;
using ScheduleRecorderBuilder = urd::builder<ScheduleRecorder, StateSymbolRepository>;
/// A state's timeline and monitors being built (a state builder holds them), borrowed, read through the state symbol
/// repository.
using TimelineBuilderView = urd::borrowed_view<Timeline, StateSymbolRepository, TimelineBuilder>;
using MonitorsBuilderView = urd::borrowed_view<Monitors, StateSymbolRepository, MonitorsBuilder>;

/// A state's storage S packed: a key, its handle in the pool of its component repository (state_storage.hpp).
template<TaskKind Kind>
using TaskPtr = std::shared_ptr<Task<Kind>>;

/// The tag of a search node, a record of its state repository: its record urd::data<Node<Kind>> holds its state's key and
/// its metric (node_data.hpp); its builder urd::builder<Node<Kind>, StateRepository<Kind>> its state as a child, which the
/// functions that make nodes make built (node_builder.hpp).
template<TaskKind Kind>
struct Node
{
    static constexpr std::string_view name = "Node";
};

/// The tag of a node and the transition that reached it (its label: a transition stored in the state repository), a
/// record of its state repository: its record holds the label's and the node's keys, its builder the label and the node,
/// each a child (labeled_node_data.hpp, labeled_node_builder.hpp).
template<TaskKind Kind>
struct LabeledNode
{
    static constexpr std::string_view name = "LabeledNode";
};

class StaticState;

/// The tag of a state: its record urd::data<State<Kind>> is the state as its repository stores it, its storages packed
/// (state_data.hpp); its builder urd::builder<State<Kind>, StateRepository<Kind>> holds them unpacked (state_builder.hpp).
template<TaskKind Kind>
struct State
{
    static constexpr std::string_view name = "State";
};

/// What a transition (a happening) does: apply an instantaneous action, start a durative action, end an open one, or
/// apply the next timed initial literals; or (INITIAL) draw the initial state of a task whose initial state is uncertain
/// (PPDDL's probabilistic initial effects: Environment::initial_successor).
enum class TransitionKind : std::uint8_t
{
    APPLY,
    START,
    END,
    TIMED_LITERAL,
    INITIAL,
};

constexpr std::string_view to_string(TransitionKind kind)
{
    switch (kind)
    {
        case TransitionKind::APPLY:
            return "apply";
        case TransitionKind::START:
            return "start";
        case TransitionKind::END:
            return "end";
        case TransitionKind::INITIAL:
            return "initial";
        case TransitionKind::TIMED_LITERAL:
            return "timed literal";
    }
    throw std::logic_error("to_string(TransitionKind): unknown kind");
}

/// An environment: what a transition leads to, as tyr lists it, and the generation of a node's successors there over the
/// three services (successor generator, state repository, axiom evaluator): tyr/planning/environments/deterministic/
/// environment.hpp, and for the environments where nature acts tyr/planning/environments/successors/environment.hpp.
template<typename E, TaskKind Kind>
class Environment;

/// The environments that list a transition's outcomes directly: a successor is its label and its outcomes (the general
/// one has distributions of them in between).
template<typename E>
concept OutcomeEnvironment = std::same_as<E, NondeterministicTag> || std::same_as<E, ProbabilisticTag>;

/// The tag of a plan in environment E: what solves a task there. A deterministic plan is a start node and the labeled
/// nodes that follow it, a record of its state repository; its record holds their keys (plan_data.hpp), its builder them
/// as children, which the functions that make plans make built: states unpacked, registered or not (plan_builder.hpp).
/// Where nature acts a solution is a policy, which has no record yet.
template<EnvironmentTag E, TaskKind Kind>
struct Plan
{
    static constexpr std::string_view name = "Plan";
};

/// The tags of a successor and its parts, records read through the state repository of their task: a transition's
/// label; an outcome in environment E (a successor state and its metric, whether it fails, and where outcomes have
/// probabilities its probability: outcome_node_data.hpp); a distribution over outcomes, which only the general
/// environment has; and a successor in environment E (a label and its outcomes, or in the general environment its
/// distributions: successor_data.hpp). The deterministic environment has no records: its successor is a successor state.
struct Transition
{
    static constexpr std::string_view name = "Transition";
};

template<NatureEnvironment E, TaskKind Kind>
struct OutcomeNode
{
    static constexpr std::string_view name = "OutcomeNode";
};

template<TaskKind Kind>
struct Distribution
{
    static constexpr std::string_view name = "Distribution";
};

template<NatureEnvironment E, TaskKind Kind>
struct Successor
{
    static constexpr std::string_view name = "Successor";
};

template<TaskKind Kind>
class StateContext;

struct StateDelta;

/// A successor's parent and its changes from it, as a hint to a state repository's insert (successor_hint.hpp).
template<TaskKind Kind>
struct SuccessorHint;

template<TaskKind Kind>
class SuccessorGenerator;
template<TaskKind Kind>
using SuccessorGeneratorPtr = std::shared_ptr<SuccessorGenerator<Kind>>;

template<TaskKind Kind>
class StateRepository;
template<TaskKind Kind>
using StateRepositoryPtr = std::shared_ptr<StateRepository<Kind>>;

/// A state read unpacked: the view of its builder (a registered state's, which holds its index, or one being built),
/// borrowed, through a state repository of its task. What every reader of a state takes: a node's state reads as it, and
/// a view that shares a builder (SharedStateBuilderView) lends it (urd::borrowed_view).
template<TaskKind Kind>
using StateBuilderView = urd::borrowed_view<State<Kind>, StateRepository<Kind>, urd::builder<State<Kind>, StateRepository<Kind>>>;
/// A state on its own, unpacked: the view of its builder, shared (the builder goes back to its repository's pool with
/// the last copy), through the repository that holds it. What a repository hands out a state as where no node holds it.
template<TaskKind Kind>
using SharedStateBuilderView = urd::shared_view<State<Kind>, StateRepository<Kind>, urd::builder<State<Kind>, StateRepository<Kind>>>;
/// A state's storages being built, borrowed, read through their state repository (which resolves the task's facts
/// through the formalism repository it nests): its fluent facts, derived atoms and numeric values.
template<TaskKind Kind>
using FactStorageBuilderView = urd::borrowed_view<FactStorage<Kind>, StateRepository<Kind>, urd::builder<FactStorage<Kind>, StateRepository<Kind>>>;
template<TaskKind Kind>
using AtomStorageBuilderView = urd::borrowed_view<AtomStorage<Kind>, StateRepository<Kind>, urd::builder<AtomStorage<Kind>, StateRepository<Kind>>>;
template<TaskKind Kind>
using NumericStorageBuilderView = urd::borrowed_view<NumericStorage<Kind>, StateRepository<Kind>, urd::builder<NumericStorage<Kind>, StateRepository<Kind>>>;
/// The successor of a transition in environment E as the environment writes it, its states neither closed under the
/// axioms nor registered, carrying its state repository: where nature acts its record's builder (its outcomes, or in the
/// general environment its distributions of them, built) and its repository
/// (tyr/planning/environments/successors/successors.hpp); a deterministic one its state, parent and label, one state
/// and no record: interning it gives a labeled node (tyr/planning/environments/deterministic/successors/successor_builder.hpp).
template<EnvironmentTag E, TaskKind Kind>
struct SuccessorBuilder;

template<TaskKind Kind>
struct SuccessorBuilder<DeterministicTag, Kind>;

/// A successor of any environment, as its services' steps take it (StateRepository::find and insert,
/// AxiomEvaluator::extend, SuccessorGenerator::applicable): its states are those of its outcomes (a deterministic one
/// has one).
template<typename S, typename Kind>
concept GeneratedSuccessor = std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>> || std::same_as<S, SuccessorBuilder<NondeterministicTag, Kind>>
                             || std::same_as<S, SuccessorBuilder<ProbabilisticTag, Kind>> || std::same_as<S, SuccessorBuilder<GeneralTag, Kind>>;

/// A successor in environment E (one where nature acts) and one packed (its record: its outcome states' keys), each
/// borrowed or owned, read through the state repository of its task.
template<NatureEnvironment E, TaskKind Kind>
using SuccessorBuilderView = urd::borrowed_view<Successor<E, Kind>, StateRepository<Kind>, urd::builder<Successor<E, Kind>, StateRepository<Kind>>>;
template<NatureEnvironment E, TaskKind Kind>
using OwnedSuccessorBuilderView = urd::owning_view<Successor<E, Kind>, StateRepository<Kind>, urd::builder<Successor<E, Kind>, StateRepository<Kind>>>;
template<NatureEnvironment E, TaskKind Kind>
using SuccessorRecordView = urd::borrowed_view<Successor<E, Kind>, StateRepository<Kind>, urd::data<Successor<E, Kind>>>;
template<NatureEnvironment E, TaskKind Kind>
using OwnedSuccessorRecordView = urd::owning_view<Successor<E, Kind>, StateRepository<Kind>, urd::data<Successor<E, Kind>>>;
/// A registered state, packed: the view of its record's index, through its repository, which must outlive it (unpack()
/// gives it unpacked, a SharedStateBuilderView).
template<TaskKind Kind>
using StateView = urd::index_view<State<Kind>, StateRepository<Kind>>;
/// A state held as a record of its own (not interned), borrowed: one of the forms a node's state takes (urd::child).
template<TaskKind Kind>
using StateRecordView = urd::borrowed_view<State<Kind>, StateRepository<Kind>, urd::data<State<Kind>>>;
/// A node being built or held (its builder: its state built), and a node packed (its record: its state's key), each
/// borrowed and read through its state repository; likewise a labeled node (its node a child: read as the view of its
/// form). A stored one is read as its index_view.
template<TaskKind Kind>
using NodeBuilder = urd::builder<Node<Kind>, StateRepository<Kind>>;
/// A stored node, labeled node and plan: the view of its index, through its repository (as a holder reads an interned
/// child).
template<TaskKind Kind>
using NodeView = urd::index_view<Node<Kind>, StateRepository<Kind>>;
template<TaskKind Kind>
using LabeledNodeView = urd::index_view<LabeledNode<Kind>, StateRepository<Kind>>;
/// A stored transition (a labeled node's label), through the state repository that stores it.
template<TaskKind Kind>
using TransitionView = urd::index_view<Transition, StateRepository<Kind>>;
/// A labeled node's label as its view reads it (urd::child_view): a stored transition, or one of the labeled node's own
/// (its builder or its record).
template<TaskKind Kind>
using TransitionChildView = urd::child_view<Transition,
                                            TransitionView<Kind>,
                                            urd::borrowed_view<Transition, StateRepository<Kind>, urd::builder<Transition, StateRepository<Kind>>>,
                                            urd::borrowed_view<Transition, StateRepository<Kind>, urd::data<Transition>>>;
template<EnvironmentTag E, TaskKind Kind>
using PlanView = urd::index_view<Plan<E, Kind>, StateRepository<Kind>>;
template<TaskKind Kind>
using NodeBuilderView = urd::borrowed_view<Node<Kind>, StateRepository<Kind>, NodeBuilder<Kind>>;
template<TaskKind Kind>
using NodeRecordView = urd::borrowed_view<Node<Kind>, StateRepository<Kind>, urd::data<Node<Kind>>>;
/// A node packed, owned (its record by value) and read through its repository, which must outlive it: what is kept of a
/// node apart from a search (a start node given, a goal node found).
template<TaskKind Kind>
using OwnedNodeRecordView = urd::owning_view<Node<Kind>, StateRepository<Kind>, urd::data<Node<Kind>>>;
/// A node owned whole (its builder by value: its state by its handle) and read through its repository, which must outlive
/// it: a node handed out on its own (as in Python, or a test's list).
template<TaskKind Kind>
using OwnedNodeBuilderView = urd::owning_view<Node<Kind>, StateRepository<Kind>, NodeBuilder<Kind>>;

/// A node unpacked, its builder shared (released with the last copy): what a node of any form gives as its builder
/// (unpack(): a stored node's and a record's with their states unpacked, a builder's view the builder itself, unowned).
template<TaskKind Kind>
using SharedNodeBuilderView = urd::shared_view<Node<Kind>, StateRepository<Kind>, NodeBuilder<Kind>>;
template<TaskKind Kind>
using LabeledNodeBuilder = urd::builder<LabeledNode<Kind>, StateRepository<Kind>>;
template<TaskKind Kind>
using LabeledNodeBuilderView = urd::borrowed_view<LabeledNode<Kind>, StateRepository<Kind>, LabeledNodeBuilder<Kind>>;
template<TaskKind Kind>
using LabeledNodeRecordView = urd::borrowed_view<LabeledNode<Kind>, StateRepository<Kind>, urd::data<LabeledNode<Kind>>>;
template<TaskKind Kind>
using OwnedLabeledNodeBuilderView = urd::owning_view<LabeledNode<Kind>, StateRepository<Kind>, LabeledNodeBuilder<Kind>>;
template<TaskKind Kind>
using OwnedLabeledNodeRecordView = urd::owning_view<LabeledNode<Kind>, StateRepository<Kind>, urd::data<LabeledNode<Kind>>>;
/// A plan of environment E being built and one packed (its record), each borrowed or owned, read through the state
/// repository of its task.
template<EnvironmentTag E, TaskKind Kind>
using PlanBuilder = urd::builder<Plan<E, Kind>, StateRepository<Kind>>;
template<EnvironmentTag E, TaskKind Kind>
using PlanBuilderView = urd::borrowed_view<Plan<E, Kind>, StateRepository<Kind>, PlanBuilder<E, Kind>>;
template<EnvironmentTag E, TaskKind Kind>
using OwnedPlanBuilderView = urd::owning_view<Plan<E, Kind>, StateRepository<Kind>, PlanBuilder<E, Kind>>;
template<EnvironmentTag E, TaskKind Kind>
using PlanRecordView = urd::borrowed_view<Plan<E, Kind>, StateRepository<Kind>, urd::data<Plan<E, Kind>>>;
template<EnvironmentTag E, TaskKind Kind>
using OwnedPlanRecordView = urd::owning_view<Plan<E, Kind>, StateRepository<Kind>, urd::data<Plan<E, Kind>>>;

template<TaskKind Kind>
class AxiomEvaluator;
template<TaskKind Kind>
using AxiomEvaluatorPtr = std::shared_ptr<AxiomEvaluator<Kind>>;

/// A state builder held by its handle, from its repository's builder storage (StateRepository::state_builder), to which it goes back
/// with the handle: what a successor is written into, and what a node holds its state as.
template<TaskKind Kind>
using StateBuilderHandle = urd::handle<urd::builder<State<Kind>, StateRepository<Kind>>>;

template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class Heuristic;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
using HeuristicPtr = std::shared_ptr<Heuristic<Kind, V>>;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class BlindHeuristic;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
using BlindHeuristicPtr = std::shared_ptr<BlindHeuristic<Kind, V>>;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class GoalCountHeuristic;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
using GoalCountHeuristicPtr = std::shared_ptr<GoalCountHeuristic<Kind, V>>;
template<TaskKind Kind>
class RPGProgram;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class AddRPGHeuristic;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
using AddRPGHeuristicPtr = std::shared_ptr<AddRPGHeuristic<Kind, V>>;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class FFRPGHeuristic;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
using FFRPGHeuristicPtr = std::shared_ptr<FFRPGHeuristic<Kind, V>>;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class MaxRPGHeuristic;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
using MaxRPGHeuristicPtr = std::shared_ptr<MaxRPGHeuristic<Kind, V>>;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class LMCutHeuristic;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
using LMCutHeuristicPtr = std::shared_ptr<LMCutHeuristic<Kind, V>>;

template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class PruningStrategy;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
using PruningStrategyPtr = std::shared_ptr<PruningStrategy<Kind, V>>;

template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class GoalStrategy;
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
using GoalStrategyPtr = std::shared_ptr<GoalStrategy<Kind, V>>;

class Statistics;
class ProgressStatistics;

namespace astar_eager
{
template<TaskKind Kind>
class WorkerEventHandler;
template<TaskKind Kind>
using WorkerEventHandlerPtr = std::unique_ptr<WorkerEventHandler<Kind>>;
template<TaskKind Kind>
class EventHandler;
template<TaskKind Kind>
using EventHandlerPtr = std::shared_ptr<EventHandler<Kind>>;
template<TaskKind Kind>
class DefaultEventHandler;
template<TaskKind Kind>
using DefaultEventHandlerPtr = std::shared_ptr<DefaultEventHandler<Kind>>;
}

namespace gbfs_lazy
{
template<TaskKind Kind>
class WorkerEventHandler;
template<TaskKind Kind>
using WorkerEventHandlerPtr = std::unique_ptr<WorkerEventHandler<Kind>>;
template<TaskKind Kind>
class EventHandler;
template<TaskKind Kind>
using EventHandlerPtr = std::shared_ptr<EventHandler<Kind>>;
template<TaskKind Kind>
class DefaultEventHandler;
template<TaskKind Kind>
using DefaultEventHandlerPtr = std::shared_ptr<DefaultEventHandler<Kind>>;
}

namespace brfs
{
template<TaskKind Kind>
class WorkerEventHandler;
template<TaskKind Kind>
using WorkerEventHandlerPtr = std::unique_ptr<WorkerEventHandler<Kind>>;
template<TaskKind Kind>
class EventHandler;
template<TaskKind Kind>
using EventHandlerPtr = std::shared_ptr<EventHandler<Kind>>;
template<TaskKind Kind>
class DefaultEventHandler;
template<TaskKind Kind>
using DefaultEventHandlerPtr = std::shared_ptr<DefaultEventHandler<Kind>>;
}

namespace iw
{
template<TaskKind Kind>
class EventHandler;
template<TaskKind Kind>
using EventHandlerPtr = std::shared_ptr<EventHandler<Kind>>;
template<TaskKind Kind>
class DefaultEventHandler;
template<TaskKind Kind>
using DefaultEventHandlerPtr = std::shared_ptr<DefaultEventHandler<Kind>>;
}

}

#endif
