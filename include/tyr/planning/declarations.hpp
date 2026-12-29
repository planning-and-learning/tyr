// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_DECLARATIONS_HPP_
#define TYR_PLANNING_DECLARATIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/bind.hpp>
#include <boost/mp11/list.hpp>
#include <boost/mp11/set.hpp>
#include <concepts>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers_decl.hpp>
#include <urd/elements/handle_decl.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/out_of_line.hpp>
#include <yggdrasil/core/unsigned_integer.hpp>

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

/// Whether the relaxed plan heuristics keep negated and derived conditions unless told otherwise: on ground tasks, the only
/// ones that support it.
template<TaskKind Kind>
inline constexpr bool default_positive_normal_form = std::same_as<Kind, GroundTag>;

/// The tags of a state's storages, values its record holds (unextended_state_data.hpp): its fluent facts and its numeric values. A
/// storage's record holds it packed, its builder unpacked (state_storage.hpp).
template<TaskKind Kind>
struct FactStorage
{
    static constexpr std::string_view name = "FactStorage";
    using storage = urd::interned;
    /// A state's storage: stored in a pool of its state repository (StateStorageKind).
    static constexpr bool state_storage = true;
};

/// The tag of an extended state's derived atoms, a builder only: stored nowhere (extended_state_builder.hpp).
template<TaskKind Kind>
struct AtomStorage
{
    static constexpr std::string_view name = "AtomStorage";
    using storage = urd::builder_only;
};

template<TaskKind Kind>
struct NumericStorage
{
    static constexpr std::string_view name = "NumericStorage";
    using storage = urd::interned;
    /// A state's storage: stored in a pool of its state repository (StateStorageKind).
    static constexpr bool state_storage = true;
};

/// Positions within a state's timeline, and within what they refer to, each a number of its own type
/// (ygg::UnsignedInteger: no index, nothing resolves it), so that what a number counts is in its type.
/// A timepoint of a timeline's temporal network (0: the origin).
struct Timepoint : ygg::UnsignedInteger<Timepoint>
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
/// ordered after, and the minimal temporal network over them. A
/// record of its state symbol repository, shared by the states whose timelines are equal: a state holds its key.
struct Timeline
{
    static constexpr std::string_view name = "Timeline";
    using storage = urd::interned;
};

/// A row of a timeline's temporal network: its bounds from one timepoint into the anchors. A record of its state symbol
/// repository, shared by the networks whose rows are equal: a network holds its key.
struct TemporalNetworkRow
{
    static constexpr std::string_view name = "TemporalNetworkRow";
    using storage = urd::interned;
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

/// A durative action started and not ended (open_action_data.hpp). A record of its state symbol repository, shared by
/// the timelines whose open actions are equal: a timeline holds its key, its builder a pooled child.
struct OpenAction
{
    static constexpr std::string_view name = "OpenAction";
    using storage = urd::interned;
};

/// A timed effect an open action's start enabled (enabled_effect_data.hpp). A record of its state symbol repository: an
/// open action holds its key, its builder a pooled child.
struct EnabledEffect
{
    static constexpr std::string_view name = "EnabledEffect";
    using storage = urd::interned;
};

/// What the happenings of a temporal plan require of their times, recorded while it is replayed, as one timeline over all
/// of them: the origin 0, then each happening after the plan's start in turn (schedule_recorder.hpp).
class ScheduleRecorder;

/// The repository of what a state holds besides its storages (its timeline), nested in its
/// state repository, over the task's formalism repository (state_symbol_repository.hpp).
class StateSymbolRepository;

/// The builders of a timeline, its network and frontier: read through the state symbol repository.
using TimelineBuilder = urd::builder<Timeline, StateSymbolRepository>;
using TemporalNetworkRowBuilder = urd::builder<TemporalNetworkRow, StateSymbolRepository>;
using TemporalNetworkBuilder = urd::builder<TemporalNetwork, StateSymbolRepository>;
/// A temporal network being built, read (its earliest schedule) through the state symbols.
using TemporalNetworkBuilderView = urd::borrowed_view<TemporalNetwork, StateSymbolRepository, TemporalNetworkBuilder>;
using FrontierBuilder = urd::builder<Frontier, StateSymbolRepository>;
using OpenActionBuilder = urd::builder<OpenAction, StateSymbolRepository>;
using EnabledEffectBuilder = urd::builder<EnabledEffect, StateSymbolRepository>;
/// A state's timeline being built (a state builder holds it), borrowed, read through the state symbol repository.
using TimelineBuilderView = urd::borrowed_view<Timeline, StateSymbolRepository, TimelineBuilder>;

/// A state's storage S packed: a key, its handle in the pool of its component repository (state_storage.hpp).
template<TaskKind Kind>
using TaskPtr = std::shared_ptr<Task<Kind>>;

/// The tag of a search node, a builder only (no record: stored nowhere): UnextendedNodeBuilder<Kind>
/// holds its state as a child (its key where it is registered and kept, built where it is made: node_builder.hpp), its
/// metric and its accumulators.
template<TaskKind Kind>
struct UnextendedNode
{
    static constexpr std::string_view name = "UnextendedNode";
    using storage = urd::builder_only;
};

class StaticState;

/// The tag of a state: its record urd::data<UnextendedState<Kind>> is the state as its repository stores it, its storages packed
/// (unextended_state_data.hpp); its builder UnextendedStateBuilder<Kind> holds them unpacked (unextended_state_builder.hpp).
template<TaskKind Kind>
struct UnextendedState
{
    static constexpr std::string_view name = "UnextendedState";
    using storage = urd::interned;
};

/// The tag of an extended state, a builder only (stored nowhere): a state and the derived atoms its axioms give it
/// (AxiomEvaluator::extend).
template<TaskKind Kind>
struct ExtendedState
{
    static constexpr std::string_view name = "ExtendedState";
    using storage = urd::builder_only;
};

/// The tag of an extended node, a builder only (stored nowhere): a node and its state extended (AxiomEvaluator::extend).
/// What a node's transitions are found from.
template<TaskKind Kind>
struct ExtendedNode
{
    static constexpr std::string_view name = "ExtendedNode";
    using storage = urd::builder_only;
};

/// An environment: what a transition leads to, as tyr lists it, and the generation of a node's successors there over the
/// three services (successor generator, state repository, axiom evaluator): tyr/planning/environments/deterministic/
/// environment.hpp, tyr/planning/environments/successors/environment.hpp for the nondeterministic and probabilistic ones,
/// and tyr/planning/environments/general/environment.hpp.
template<typename E, TaskKind Kind>
class Environment;

/// The environments that list a transition's outcomes directly: a successor is its label and its outcomes (the general
/// one has distributions of them in between).
template<typename E>
concept OutcomeEnvironment = std::same_as<E, NondeterministicTag> || std::same_as<E, ProbabilisticTag>;

/// The tag of a plan in environment E: what solves a task there. A deterministic plan is a start node and the successors
/// that follow it, a builder only (no record: stored nowhere), holding them built: states unpacked, registered or not
/// (plan_builder.hpp). Where nature acts a solution is a policy, which has none yet.
template<EnvironmentTag E, TaskKind Kind>
struct Plan
{
    static constexpr std::string_view name = "Plan";
    using storage = urd::builder_only;
};

/// The tags of a transition (a happening), builders only (no record: stored nowhere) read through the state repository
/// of their task, one per kind: an
/// action applied (instantaneous) or started (durative: its action tells), its action binding; an open action ended, its
/// action binding and its position among its state's open actions; the next timed initial literals; the initial state
/// drawn (a task whose initial state is uncertain: PPDDL's probabilistic initial effects: the successor of the initial node by it).
/// A TransitionVariant is the one it is (what a successor's label holds), as an ActionVariant is an action.
struct ActionTransition
{
    static constexpr std::string_view name = "ActionTransition";
    using storage = urd::builder_only;
};

struct EndTransition
{
    static constexpr std::string_view name = "EndTransition";
    using storage = urd::builder_only;
};

struct TimedLiteralTransition
{
    static constexpr std::string_view name = "TimedLiteralTransition";
    using storage = urd::builder_only;
};

struct InitialTransition
{
    static constexpr std::string_view name = "InitialTransition";
    using storage = urd::builder_only;
};

struct TransitionVariant
{
    static constexpr std::string_view name = "TransitionVariant";
    using storage = urd::builder_only;
};

/// The transition a TransitionVariant is: one of its kinds, named by their tags (builders only: no key).
using TransitionKinds = urd::flat_variant<ActionTransition, EndTransition, TimedLiteralTransition, InitialTransition>;

/// The tags of a successor and its parts, builders only (no record: stored nowhere) read through the state repository of
/// their task: an outcome in environment E (a successor state and its metric, whether it fails, and where outcomes have
/// probabilities its probability: outcome_node_builder.hpp); a distribution over outcomes, which only the general
/// environment has; and a successor in environment E (a label and its outcomes, or in the general environment its
/// distributions: successor_builder.hpp; deterministic: its label and its node).
template<NatureEnvironment E, TaskKind Kind>
struct OutcomeNode
{
    static constexpr std::string_view name = "OutcomeNode";
    using storage = urd::builder_only;
};

template<TaskKind Kind>
struct Distribution
{
    static constexpr std::string_view name = "Distribution";
    using storage = urd::builder_only;
};

template<EnvironmentTag E, TaskKind Kind>
struct Successor
{
    static constexpr std::string_view name = "Successor";
    using storage = urd::builder_only;
};

template<TaskKind Kind>
class StateContext;
template<TaskKind Kind>
class ExtendedStateContext;

struct StateDelta;

/// A successor's parent and its changes from it, as a hint to a state repository's insert (successor_hint.hpp).
template<TaskKind Kind>
struct SuccessorHint;

template<TaskKind Kind>
class SuccessorGenerator;
template<TaskKind Kind>
using SuccessorGeneratorPtr = std::shared_ptr<SuccessorGenerator<Kind>>;

/// The kinds whose builders a state repository holds (StateRepositoryBuilderTypes: states/state_repository.hpp), each before
/// the parts it holds.
template<TaskKind Kind>
using StateRepositoryTypes = boost::mp11::mp_list<Successor<NondeterministicTag, Kind>,
                                                  Successor<ProbabilisticTag, Kind>,
                                                  Successor<GeneralTag, Kind>,
                                                  Distribution<Kind>,
                                                  OutcomeNode<NondeterministicTag, Kind>,
                                                  OutcomeNode<ProbabilisticTag, Kind>,
                                                  OutcomeNode<GeneralTag, Kind>,
                                                  Plan<DeterministicTag, Kind>,
                                                  Successor<DeterministicTag, Kind>,
                                                  UnextendedNode<Kind>,
                                                  TransitionVariant,
                                                  ActionTransition,
                                                  EndTransition,
                                                  TimedLiteralTransition,
                                                  InitialTransition,
                                                  ygg::Row<formalism::ActionVariant<LiftedTag>>,
                                                  UnextendedState<Kind>,
                                                  FactStorage<Kind>,
                                                  AtomStorage<Kind>,
                                                  NumericStorage<Kind>,
                                                  Timeline,
                                                  OpenAction,
                                                  EnabledEffect,
                                                  TemporalNetworkRow>;

/// Whether a worker of a state repository (make_worker) shares its storage, written to by several threads, or gets
/// storage of its own.
enum class StorageSharing : std::uint8_t
{
    PRIVATE,
    SHARED,
};

template<TaskKind Kind>
class StateRepository;
template<TaskKind Kind>
using StateRepositoryPtr = std::shared_ptr<StateRepository<Kind>>;

/// A state read unpacked: the view of its builder (a registered state's, which holds its index, or one being built),
/// borrowed, through a state repository of its task. What every reader of a state takes: a node's state reads as it, and
/// a view that shares a builder (SharedUnextendedStateBuilderView) lends it (urd::borrowed_view).
/// A state's builder, read through its state repository.
template<TaskKind Kind>
using UnextendedStateBuilder = urd::builder<UnextendedState<Kind>, StateRepository<Kind>>;
template<TaskKind Kind>
using UnextendedStateBuilderView = urd::borrowed_view<UnextendedState<Kind>, StateRepository<Kind>, UnextendedStateBuilder<Kind>>;
/// A state on its own, unpacked: the view of its builder, shared (the builder goes back to its repository's pool with
/// the last copy), through the repository that holds it. What a repository hands out a state as where no node holds it.
template<TaskKind Kind>
using SharedUnextendedStateBuilderView = urd::shared_view<UnextendedState<Kind>, StateRepository<Kind>, UnextendedStateBuilder<Kind>>;
/// An extended state: its builder, held by value (it shares the state it extends), the view that borrows it and the one
/// that owns it, read through the state's repository.
template<TaskKind Kind>
using ExtendedStateBuilder = urd::builder<ExtendedState<Kind>, StateRepository<Kind>>;
template<TaskKind Kind>
using ExtendedStateBuilderView = urd::borrowed_view<ExtendedState<Kind>, StateRepository<Kind>, ExtendedStateBuilder<Kind>>;
template<TaskKind Kind>
using OwnedExtendedStateBuilderView = urd::owning_view<ExtendedState<Kind>, StateRepository<Kind>, ExtendedStateBuilder<Kind>>;
/// The storages of a state and of an extended one being built, borrowed, read through their state repository (which
/// resolves the task's facts through the formalism repository it nests): fluent facts, derived atoms and numeric values.
template<TaskKind Kind>
using FactStorageBuilderView = urd::borrowed_view<FactStorage<Kind>, StateRepository<Kind>, urd::builder<FactStorage<Kind>, StateRepository<Kind>>>;
template<TaskKind Kind>
using AtomStorageBuilder = urd::builder<AtomStorage<Kind>, StateRepository<Kind>>;
template<TaskKind Kind>
using AtomStorageBuilderView = urd::borrowed_view<AtomStorage<Kind>, StateRepository<Kind>, urd::builder<AtomStorage<Kind>, StateRepository<Kind>>>;
template<TaskKind Kind>
using NumericStorageBuilderView = urd::borrowed_view<NumericStorage<Kind>, StateRepository<Kind>, urd::builder<NumericStorage<Kind>, StateRepository<Kind>>>;
/// A successor in environment E as the environment writes it from a node, not
/// registered: its record's builder (its label and its outcomes, or in the general environment its distributions of
/// them, or a deterministic one's node), read through the node's state repository, which the steps that close and
/// register it take.
template<EnvironmentTag E, TaskKind Kind>
using SuccessorBuilder = urd::builder<Successor<E, Kind>, StateRepository<Kind>>;

/// A successor of any environment, as its services' steps take it (StateRepository::find and insert,
/// AxiomEvaluator::extend, SuccessorGenerator::applicable): its states are those of its outcomes (a deterministic one
/// has one).
template<typename S, typename Kind>
concept GeneratedSuccessor = std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>> || std::same_as<S, SuccessorBuilder<NondeterministicTag, Kind>>
                             || std::same_as<S, SuccessorBuilder<ProbabilisticTag, Kind>> || std::same_as<S, SuccessorBuilder<GeneralTag, Kind>>;

/// A successor in environment E (a builder only: it has no record and is stored nowhere), borrowed or owned, read through
/// the state repository of its task.
template<EnvironmentTag E, TaskKind Kind>
using SuccessorBuilderView = urd::borrowed_view<Successor<E, Kind>, StateRepository<Kind>, SuccessorBuilder<E, Kind>>;
template<EnvironmentTag E, TaskKind Kind>
using OwnedSuccessorBuilderView = urd::owning_view<Successor<E, Kind>, StateRepository<Kind>, SuccessorBuilder<E, Kind>>;
/// A registered state, packed: the view of its record's index, through its repository, which must outlive it (unpack()
/// gives it unpacked, a SharedUnextendedStateBuilderView).
template<TaskKind Kind>
using UnextendedStateView = urd::index_view<UnextendedState<Kind>, StateRepository<Kind>>;
/// A node (its builder: its state by its key or built), borrowed and read through its state repository; likewise a
/// successor (its node a child: read as the view of its builder).
template<TaskKind Kind>
using UnextendedNodeBuilder = urd::builder<UnextendedNode<Kind>, StateRepository<Kind>>;
/// A transition a node offers: a transition built (borrowed: valid during the callback that receives it), read through
/// the state repository it is built in.
/// A transition's builder (a builder only), read through the state repository it is built in.
template<TaskKind Kind>
using TransitionVariantBuilder = urd::builder<TransitionVariant, StateRepository<Kind>>;
template<TaskKind Kind>
using TransitionLabel = urd::borrowed_view<TransitionVariant, StateRepository<Kind>, TransitionVariantBuilder<Kind>>;
/// A successor's label as its view reads it (urd::child_view): the successor's own transition, its builder's view (a
/// transition is a builder only: it is stored nowhere).
template<TaskKind Kind>
using TransitionVariantChildView = urd::child_view<TransitionVariant, StateRepository<Kind>>;
template<TaskKind Kind>
using UnextendedNodeBuilderView = urd::borrowed_view<UnextendedNode<Kind>, StateRepository<Kind>, UnextendedNodeBuilder<Kind>>;
/// A node owned (its builder by value) and read through its repository, which must outlive it: a node handed out on its
/// own, or kept apart from a search (a start node given, a goal node found: its state by its key, keyed_node).
template<TaskKind Kind>
using OwnedUnextendedNodeBuilderView = urd::owning_view<UnextendedNode<Kind>, StateRepository<Kind>, UnextendedNodeBuilder<Kind>>;

/// A node's builder shared (unpack(): a builder's view the builder itself, unowned).
template<TaskKind Kind>
using SharedUnextendedNodeBuilderView = urd::shared_view<UnextendedNode<Kind>, StateRepository<Kind>, UnextendedNodeBuilder<Kind>>;
/// An extended node: its builder, held by value (it shares the node it extends), the view that borrows it and the one that
/// owns it, read through the node's state repository.
template<TaskKind Kind>
using ExtendedNodeBuilder = urd::builder<ExtendedNode<Kind>, StateRepository<Kind>>;
template<TaskKind Kind>
using ExtendedNodeBuilderView = urd::borrowed_view<ExtendedNode<Kind>, StateRepository<Kind>, ExtendedNodeBuilder<Kind>>;
template<TaskKind Kind>
using OwnedExtendedNodeBuilderView = urd::owning_view<ExtendedNode<Kind>, StateRepository<Kind>, ExtendedNodeBuilder<Kind>>;
/// A plan of environment E (a builder only: it has no record and is stored nowhere), borrowed or owned, read through
/// the state repository of its task.
template<EnvironmentTag E, TaskKind Kind>
using PlanBuilder = urd::builder<Plan<E, Kind>, StateRepository<Kind>>;
template<EnvironmentTag E, TaskKind Kind>
using PlanBuilderView = urd::borrowed_view<Plan<E, Kind>, StateRepository<Kind>, PlanBuilder<E, Kind>>;
template<EnvironmentTag E, TaskKind Kind>
using OwnedPlanBuilderView = urd::owning_view<Plan<E, Kind>, StateRepository<Kind>, PlanBuilder<E, Kind>>;

template<TaskKind Kind>
class AxiomEvaluator;
template<TaskKind Kind>
using AxiomEvaluatorPtr = std::shared_ptr<AxiomEvaluator<Kind>>;

/// A state builder held by its handle, from its repository's builder storage (StateRepository::state_builder), to which it goes back
/// with the handle: what a successor is written into, and what a node holds its state as.
template<TaskKind Kind>
using UnextendedStateBuilderHandle = urd::handle<UnextendedStateBuilder<Kind>>;

template<TaskKind Kind>
class Heuristic;
template<TaskKind Kind>
using HeuristicPtr = std::shared_ptr<Heuristic<Kind>>;
template<TaskKind Kind>
class BlindHeuristic;
template<TaskKind Kind>
using BlindHeuristicPtr = std::shared_ptr<BlindHeuristic<Kind>>;
template<TaskKind Kind>
class GoalCountHeuristic;
template<TaskKind Kind>
using GoalCountHeuristicPtr = std::shared_ptr<GoalCountHeuristic<Kind>>;
template<TaskKind Kind>
class LandmarkCountHeuristic;
template<TaskKind Kind>
using LandmarkCountHeuristicPtr = std::shared_ptr<LandmarkCountHeuristic<Kind>>;
template<TaskKind Kind>
class RPGProgram;
template<TaskKind Kind>
class AddRPGHeuristic;
template<TaskKind Kind>
using AddRPGHeuristicPtr = std::shared_ptr<AddRPGHeuristic<Kind>>;
template<TaskKind Kind>
class FFRPGHeuristic;
template<TaskKind Kind>
using FFRPGHeuristicPtr = std::shared_ptr<FFRPGHeuristic<Kind>>;
template<TaskKind Kind>
class MaxRPGHeuristic;
template<TaskKind Kind>
using MaxRPGHeuristicPtr = std::shared_ptr<MaxRPGHeuristic<Kind>>;
template<TaskKind Kind>
class LMCutHeuristic;
template<TaskKind Kind>
using LMCutHeuristicPtr = std::shared_ptr<LMCutHeuristic<Kind>>;

template<TaskKind Kind>
class PruningStrategy;
template<TaskKind Kind>
using PruningStrategyPtr = std::shared_ptr<PruningStrategy<Kind>>;

template<TaskKind Kind>
class GoalStrategy;
template<TaskKind Kind>
using GoalStrategyPtr = std::shared_ptr<GoalStrategy<Kind>>;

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

/// A state repository's builders, of its kinds but its plans and states (whose views tyr writes itself: a plan's every
/// view, planning/environments/deterministic/plans/plan_view.hpp; a state's builder's, planning/states/unextended_state_view.hpp), are
/// written (as are their views), compared and hashed out of line, in src/planning/formatter.cpp: a source writing or
/// comparing a record calls them instead of compiling them for every record below it (urd/elements/out_of_line.hpp).
template<tyr::TaskKind Kind>
struct urd::out_of_line<tyr::planning::StateRepository<Kind>>
{
    using kinds = boost::mp11::mp_remove_if_q<
        tyr::planning::StateRepositoryTypes<Kind>,
        boost::mp11::mp_bind<boost::mp11::mp_set_contains,
                             boost::mp11::mp_list<tyr::planning::Plan<tyr::DeterministicTag, Kind>, tyr::planning::UnextendedState<Kind>>,
                             boost::mp11::_1>>;
};

#endif
