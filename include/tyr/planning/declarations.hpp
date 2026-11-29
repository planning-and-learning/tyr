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

/// A state's agenda: the ends of its running durative actions (temporal planning; empty otherwise).
template<TaskKind Kind>
struct TemporalStorage
{
    static constexpr std::string_view name = "TemporalStorage";
    /// A state's storage: stored in a pool of its state repository (StateStorageKind).
    static constexpr bool state_storage = true;
};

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
/// apply the next timed initial literals.
enum class TransitionKind : std::uint8_t
{
    APPLY,
    START,
    END,
    TIMED_LITERAL,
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
        case TransitionKind::TIMED_LITERAL:
            return "timed literal";
    }
    throw std::logic_error("to_string(TransitionKind): unknown kind");
}

/// The environments a successor function works in: what nature does once a transition is chosen. A function names its
/// environment as its first template argument (successor<DeterministicTag>(...)); the generator is the same in
/// all of them.
/// Nothing: a transition has one successor state.
struct DeterministicTag
{
};

/// An adversary picks one of a transition's outcomes (oneof).
struct NondeterministicTag
{
};

/// Chance draws one of a transition's outcomes (probabilistic).
struct ProbabilisticTag
{
};

/// The general case, which the others specialize: an adversary picks a distribution, chance draws an outcome from it
/// (oneof and probabilistic effects, in any nesting).
struct GeneralTag
{
};

template<typename E>
concept EnvironmentTag =
    std::same_as<E, DeterministicTag> || std::same_as<E, NondeterministicTag> || std::same_as<E, ProbabilisticTag> || std::same_as<E, GeneralTag>;

/// An environment: what nature does once a transition is chosen, and the generation of a node's successors there over the
/// three services (successor generator, state repository, axiom evaluator): tyr/planning/environments/deterministic/
/// environment.hpp, and for the environments where nature acts tyr/planning/environments/successors/environment.hpp.
template<typename E, TaskKind Kind>
class Environment;

/// The environments in which nature acts: a transition has outcomes (every one but the deterministic).
template<typename E>
concept NatureEnvironment = std::same_as<E, NondeterministicTag> || std::same_as<E, ProbabilisticTag> || std::same_as<E, GeneralTag>;

/// The environments in which chance draws: an outcome carries its probability.
template<typename E>
concept ChanceEnvironment = std::same_as<E, ProbabilisticTag> || std::same_as<E, GeneralTag>;

/// The environments in which nature picks among a transition's outcomes directly, an adversary or chance alone: a
/// successor is its label and its outcomes (the general one has distributions of them in between).
template<typename E>
concept OutcomeEnvironment = std::same_as<E, NondeterministicTag> || std::same_as<E, ProbabilisticTag>;

/// What a task's actions ask of an environment: whether some action has a oneof, some a probabilistic effect, and whether
/// the task is temporal (a durative action or a timed initial literal). A successor generator computes them once
/// (features()); an algorithm checks them when it is set up (require).
struct TaskFeatures
{
    bool oneof = false;
    bool probabilistic = false;
    bool temporal = false;
};

/// Whether environment E gives a task of these features its exact successors: the deterministic one where nature chooses
/// nothing, the nondeterministic one where chance draws nothing, the probabilistic one where no adversary picks.
template<EnvironmentTag E>
constexpr bool supports(TaskFeatures features) noexcept
{
    if constexpr (std::same_as<E, DeterministicTag>)
        return !features.oneof && !features.probabilistic;
    else if constexpr (std::same_as<E, NondeterministicTag>)
        return !features.probabilistic;
    else if constexpr (std::same_as<E, ProbabilisticTag>)
        return !features.oneof;
    else
        return true;
}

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
/// label; an outcome in environment E (a successor state and its metric, whether it fails, and where chance draws its
/// probability: outcome_node_data.hpp); a distribution over outcomes, which only the general environment has; and a
/// successor in environment E (a label and its outcomes, or in the general environment the distributions an adversary
/// picks from: successor_data.hpp). The deterministic environment has no records: its successor is a successor state.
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

/// A deterministic transition's successor as the generator writes it: its state, its parent and its changes to it, and
/// its label (tyr/planning/environments/deterministic/successors/successor_builder.hpp). It has no record: interning it
/// gives a labeled node.
template<TaskKind Kind>
struct DeterministicSuccessorBuilder;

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
template<TaskKind Kind>
using TemporalStorageBuilderView = urd::borrowed_view<TemporalStorage<Kind>, StateRepository<Kind>, urd::builder<TemporalStorage<Kind>, StateRepository<Kind>>>;
/// The successor of a transition in environment E as the environment writes it, its states neither closed under the
/// axioms nor registered, carrying its state repository: a deterministic one its state, parent and label
/// (DeterministicSuccessorBuilder: one state); one where nature acts its record's builder (its outcomes, or in the general
/// environment its distributions of them, built) and its repository (NatureSuccessorBuilder).
template<NatureEnvironment E, TaskKind Kind>
struct NatureSuccessorBuilder;

template<EnvironmentTag E, TaskKind Kind>
struct successor_builder
{
    using type = NatureSuccessorBuilder<E, Kind>;
};

template<TaskKind Kind>
struct successor_builder<DeterministicTag, Kind>
{
    using type = DeterministicSuccessorBuilder<Kind>;
};

template<EnvironmentTag E, TaskKind Kind>
using SuccessorBuilder = typename successor_builder<E, Kind>::type;

/// A successor of any environment, as its services' steps take it (StateRepository::find and intern,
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

/// A state builder held by its handle, from its repository's builder storage (state_builder), to which it goes back
/// with the handle: what a successor is written into, and what a node holds its state as.
template<TaskKind Kind>
using StateBuilderHandle = urd::handle<urd::builder<State<Kind>, StateRepository<Kind>>>;

// The free functions over a state repository that its views read: declared here, defined with the repository
// (state_repository.hpp, src/planning/states/state_repository.cpp).

/// A state builder of `repository`'s storage, its storages' builders checked out with it, emptied for its task: what a
/// state is written into. It goes back with its handle, which the repository must outlive.
template<TaskKind Kind>
StateBuilderHandle<Kind> state_builder(const StateRepository<Kind>& repository);

/// A state record unpacked into a state builder, its storages read through `repository`'s generic unpack_built: a
/// registered one's (its index not set here) or one held outside, packed in its storage but not registered.
template<TaskKind Kind>
StateBuilderHandle<Kind> unpack(const StateRepository<Kind>& repository, const urd::data<State<Kind>>& packed);

/// A registered state unpacked into a state builder (its index set).
template<TaskKind Kind>
StateBuilderHandle<Kind> registered_state(const StateRepository<Kind>& repository, urd::index<State<Kind>> state_index);

/// A state held by its handle, shared: released with its last copy, keeping `repository` alive meanwhile (a state held
/// where nothing else keeps its repository, as in Python). Its slot and its control block are the repository's, pooled:
/// sharing allocates nothing once as many states have been shared at once.
template<TaskKind Kind>
[[nodiscard]] SharedStateBuilderView<Kind> share(const StateRepository<Kind>& repository, StateBuilderHandle<Kind> state);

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
