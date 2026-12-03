// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STATE_REPOSITORY_HPP_
#define TYR_PLANNING_STATES_STATE_REPOSITORY_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_builder.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_data.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_data.hpp"
#include "tyr/planning/environments/general/successors/distribution_data.hpp"
#include "tyr/planning/environments/general/successors/successor_data.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_data.hpp"
#include "tyr/planning/environments/successors/outcome_node_data.hpp"
#include "tyr/planning/environments/successors/successor_data.hpp"
#include "tyr/planning/nodes/node_data.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_view.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"
#include "tyr/planning/states/successor_hint.hpp"
#include "tyr/planning/successors/transition_data.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <atomic>
#include <boost/mp11.hpp>
#include <boost/mp11/detail/mp_list.hpp>
#include <concepts>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <urd/config.hpp>
#include <urd/elements/builder.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/buffers.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/builder.hpp>
#include <yggdrasil/formalism/keyed.hpp>
#include <yggdrasil/formalism/nested.hpp>
#include <yggdrasil/formalism/part_instantiations.hpp>
#include <yggdrasil/formalism/symbol_repository.hpp>

namespace tyr::planning
{

/// The storages of a state, each once: its fluent facts, derived atoms and numeric values. The state repository's keys and
/// pools of them follow this list; its timeline is a record of the state symbol repository it nests.
template<TaskKind Kind>
using StateStorageTypes = boost::mp11::mp_list<FactStorage<Kind>, AtomStorage<Kind>, NumericStorage<Kind>>;

/// The builder types read through a state repository (yggdrasil's NamesList): a successor and its parts (a distribution,
/// an outcome, a transition's label, an action binding's row), a plan and its parts (a labeled node, a node) and a state
/// (its storages held in place). Each before the parts it holds: a builder that went back to its pool holds its parts
/// until it is checked out again, and a storage's pools are destroyed in type order (ygg::Family), so the pools of its
/// parts outlive its own.
template<TaskKind Kind>
struct StateRepositoryBuilderTypes :
    ygg::formalism::Builders<Successor<DeterministicTag, Kind>,
                             Successor<NondeterministicTag, Kind>,
                             Successor<ProbabilisticTag, Kind>,
                             Successor<GeneralTag, Kind>,
                             Distribution<Kind>,
                             OutcomeNode<NondeterministicTag, Kind>,
                             OutcomeNode<ProbabilisticTag, Kind>,
                             OutcomeNode<GeneralTag, Kind>,
                             Plan<DeterministicTag, Kind>,
                             LabeledNode<Kind>,
                             Node<Kind>,
                             TransitionVariant,
                             ActionTransition,
                             EndTransition,
                             TimedLiteralTransition,
                             InitialTransition,
                             ygg::Row<formalism::ActionVariant<LiftedTag>>,
                             State<Kind>,
                             Timeline>
{
};

/// The pools of a state repository's builders and scratch records, interned into it.
template<TaskKind Kind>
using StateRepositoryBuilderStorage = ygg::formalism::BasicBuilderStorage<StateRepository<Kind>, StateRepositoryBuilderTypes<Kind>>;

/// A worker's scratch outside a successor generator, drawn empty, their buffers kept: schedule recorders (a plan's
/// schedule) and what an arranged enumeration keeps: the transitions it offers (copies of its labels), their views, and
/// the order they are generated in.
template<TaskKind Kind>
using StateRepositoryBuffers = ygg::Buffers<ScheduleRecorder,
                                            urd::Store<urd::sequence<urd::builder<TransitionVariant, StateRepository<Kind>>>>,
                                            std::vector<TransitionLabel<Kind>>,
                                            std::vector<std::size_t>>;

/// The stores of records of kinds Ts that workers share (yggdrasil's SymbolStores, thread-safe).
template<typename... Ts>
using ConcurrentSymbolStores = ygg::formalism::SymbolStores<true, Ts...>;

/// Always owned by a StateRepositoryPtr (create): the states it hands out keep it alive. A keyed repository
/// (ygg::formalism::KeyedRepository) of its own parts, each a store shared by its workers: its states' records, and the
/// pools of their storages (StoragePool: a storage's key is its pool's handle); over its task's formalism repository,
/// nested read only, through which a state's storages read the task's facts. Its records are read, viewed, found and
/// inserted, and a state's builder interned (its storages first, into their pools), by the keyed members (operator[],
/// at, view, find, insert); a state's builder by find(state) and insert(state), as its changes to its parent where it is a
/// successor. Its domain operations below (successors, transitions) store through them.
template<TaskKind Kind>
class StateRepository :
    public ygg::formalism::KeyedRepository<StateRepository<Kind>>,
    public ygg::formalism::Nests<StateRepository<Kind>, ygg::formalism::Nested<StateSymbolRepository>>,
    public std::enable_shared_from_this<StateRepository<Kind>>
{
private:
    struct Impl;

    explicit StateRepository(std::unique_ptr<Impl> impl);

    /// A private repository; with `concurrent`, one whose workers (make_worker) share canonical state storage.
    explicit StateRepository(const TaskPtr<Kind>& task, bool concurrent);

public:
    /// The kinds of record it stores, each once: its states, its nodes, labeled nodes and plans, and the successors of
    /// each environment and their parts.
    using SymbolTypes = boost::mp11::mp_list<State<Kind>,
                                             Node<Kind>,
                                             LabeledNode<Kind>,
                                             Plan<DeterministicTag, Kind>,
                                             TransitionVariant,
                                             ActionTransition,
                                             EndTransition,
                                             TimedLiteralTransition,
                                             InitialTransition,
                                             OutcomeNode<NondeterministicTag, Kind>,
                                             OutcomeNode<ProbabilisticTag, Kind>,
                                             OutcomeNode<GeneralTag, Kind>,
                                             Distribution<Kind>,
                                             Successor<NondeterministicTag, Kind>,
                                             Successor<ProbabilisticTag, Kind>,
                                             Successor<GeneralTag, Kind>>;
    /// Their stores, one per kind (thread-safe, so that workers share them).
    using Symbols = boost::mp11::mp_apply<ConcurrentSymbolStores, SymbolTypes>;

    /// The keys of its records (a repository nesting it resolves them here: ygg::formalism::Nests).
    using SymbolKeys = boost::mp11::mp_transform<urd::key, SymbolTypes>;
    /// The keys of its states' storages (each its pool's handle).
    using StorageKeys = boost::mp11::mp_transform<urd::key, StateStorageTypes<Kind>>;
    /// The keys it resolves itself: its records', and its states' storages'.
    using KeyTypes = boost::mp11::mp_append<SymbolKeys, StorageKeys>;

    /// Its own parts' stores and the keys each resolves (ygg::formalism::HeldPart<StateRepository, P>): its records,
    /// and a pool per storage of its states.
    using PartStores = boost::mp11::mp_push_front<boost::mp11::mp_transform<StoragePool, StateStorageTypes<Kind>>, Symbols>;
    using PartKeys = boost::mp11::mp_push_front<boost::mp11::mp_transform<boost::mp11::mp_list, StorageKeys>, SymbolKeys>;

    /// Part P of its own, read (Writable false) or written into.
    template<bool Writable, std::size_t P>
    using Part = ygg::formalism::HeldPart<std::conditional_t<Writable, StateRepository, const StateRepository>, P>;

    /// Part P of its own, by types (W: whether written into, P: its position).
    template<typename W, typename P>
    using IndexedPart = Part<W::value, P::value>;

    /// The positions of its parts.
    using PartPositions = boost::mp11::mp_iota<boost::mp11::mp_size<PartStores>>;

    /// Its own parts (ygg::formalism::key_parts).
    template<bool Writable>
    using OwnParts =
        boost::mp11::mp_rename<boost::mp11::mp_transform<IndexedPart, boost::mp11::mp_fill<PartPositions, std::bool_constant<Writable>>, PartPositions>,
                               std::tuple>;

    // Made and kept by its owner.

    /// A repository of `task`'s states, shared (its states keep it alive); with `concurrent`, one whose workers
    /// (make_worker) share canonical state storage.
    [[nodiscard]] static StateRepositoryPtr<Kind> create(const TaskPtr<Kind>& task, bool concurrent = false);
    ~StateRepository();

    StateRepository(const StateRepository&) = delete;
    StateRepository& operator=(const StateRepository&) = delete;
    StateRepository(StateRepository&&) = delete;
    StateRepository& operator=(StateRepository&&) = delete;

    [[nodiscard]] StateRepositoryPtr<Kind> make_worker() const;

    // The repository itself: its task, its storage, its place among its workers.

    const TaskPtr<Kind>& task() const noexcept;
    bool shares_storage_with(const StateRepository& other) const noexcept;
    [[nodiscard]] bool is_concurrent() const noexcept;
    /// The index of this worker among the repositories sharing its storage.
    [[nodiscard]] ygg::uint_t worker_index() const noexcept;
    /// The repository's number, as urd's views ask of a context: the identity of the storage that owns the states,
    /// shared by all workers of a cohort.
    [[nodiscard]] std::size_t layer() const noexcept;

    /// No layer below it: its workers share its states instead.
    [[nodiscard]] const StateRepository* parent() const noexcept { return nullptr; }

    /// This worker's builder storage: builders checked out of it (ygg::formalism::checkout)
    /// are emptied, their buffers kept, so a state or successor written into reused ones allocates nothing once they have
    /// grown; its scratch records intern them (insert(builder, storage)). The repository must outlive its handles.
    StateRepositoryBuilderStorage<Kind>& builders() const;

    /// This worker's scratch buffers (draw<ScheduleRecorder>()): drawn empty, their buffers kept, so scheduling a plan
    /// allocates nothing once they have grown. The repository must outlive its handles.
    StateRepositoryBuffers<Kind>& buffers() const;

    /// All repositories sharing this storage must be quiescent while inspecting memory usage. Its own, as the storage
    /// pools' shared sets are not reached through their parts (KeyedRepository::memory_usage<T>).
    [[nodiscard]] size_t memory_usage() const noexcept;

    // States: written into a builder, closed under the axioms elsewhere, looked up and registered here, read back.

    /// A state builder of this repository's storage, its storages' builders checked out with it, emptied for its task:
    /// what a state is written into. It goes back with its handle, which the repository must outlive.
    [[nodiscard]] StateBuilderHandle<Kind> state_builder() const;

    /// The task's initial state, registered.
    StateBuilderHandle<Kind> initial_state(AxiomEvaluator<Kind>& axiom_evaluator);
    /// A state of the given fluent facts and function term values, registered.
    StateBuilderHandle<Kind>
    create_state(AxiomEvaluator<Kind>& axiom_evaluator,
                 const urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>>& fluent_facts,
                 const urd::Store<urd::sequence<std::pair<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>, ygg::float_t>>>& fterm_values);
    /// The facts as views: borrowed (stored facts, FDRFactView) or owned (a state's, computed on the fly).
    template<urd::ViewOf<formalism::FDRFact<formalism::FluentTag>> FactView>
    StateBuilderHandle<Kind> create_state(AxiomEvaluator<Kind>& axiom_evaluator,
                                          const urd::Store<urd::sequence<FactView>>& fluent_facts,
                                          const urd::Store<urd::sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>>& fterm_values);

    /// An already extended state of this repository's task, copied into a builder of it and registered; the source is
    /// read only.
    StateBuilderHandle<Kind> insert(const StateBuilderView<Kind>& source);

    /// A registered state unpacked into a state builder (its index set).
    [[nodiscard]] StateBuilderHandle<Kind> registered_state(urd::index<State<Kind>> state) const;

    /// A state held by its handle, shared: released with its last copy, keeping this repository alive meanwhile (a state
    /// held where nothing else keeps its repository, as in Python). Its slot and its control block are the repository's,
    /// pooled: sharing allocates nothing once as many states have been shared at once.
    [[nodiscard]] SharedStateBuilderView<Kind> share(StateBuilderHandle<Kind> state) const;

    /// A state unpacked, shared as share() shares it (urd::Unpacks, urd::UnpacksRecords): a registered one by its index
    /// (registered_state), a record held outside it.
    [[nodiscard]] std::shared_ptr<const urd::builder<State<Kind>, StateRepository>> unpack(urd::index<State<Kind>> state) const;
    [[nodiscard]] std::shared_ptr<const urd::builder<State<Kind>, StateRepository>> unpack(const urd::data<State<Kind>>& record) const;

    // Nodes.

    /// The initial node: the task's initial state, registered, and its metric, read through this repository (its builder
    /// taken out with release()).
    [[nodiscard]] OwnedNodeBuilderView<Kind> initial_node(AxiomEvaluator<Kind>& axiom_evaluator);

    /// A node unpacked, shared (urd::Unpacks, urd::UnpacksRecords): a stored one by its index, a record held outside it, each
    /// with its state unpacked (a registered state's builder, its index kept) and its metric.
    [[nodiscard]] std::shared_ptr<const urd::builder<Node<Kind>, StateRepository>> unpack(urd::index<Node<Kind>> node) const;
    [[nodiscard]] std::shared_ptr<const urd::builder<Node<Kind>, StateRepository>> unpack(const urd::data<Node<Kind>>& record) const;

    // Successors of any environment: the steps the services share.

    /// The keyed lookup and insert of a record (ygg::formalism::KeyedRepository), beside those of a successor below.
    using ygg::formalism::KeyedRepository<StateRepository<Kind>>::find;
    using ygg::formalism::KeyedRepository<StateRepository<Kind>>::insert;

    /// A state's builder looked up by its identity (nothing stored), or registered: either gives a state registered
    /// already its index and its derived atoms, so its axioms need not be evaluated again. A successor's state (one with a
    /// parent) is looked up and stored as its changes to its parent where the parent is registered in this repository's
    /// storage (each pool reuses the parent's unchanged parts), whole otherwise; once it has its index, its parent is
    /// dropped.
    std::optional<StateView<Kind>> find(urd::builder<State<Kind>, StateRepository>& state);
    std::pair<StateView<Kind>, bool> insert(urd::builder<State<Kind>, StateRepository>& state);

    /// The lookup for a successor of any environment (a builder of this repository, or of another of its task): each of
    /// its states (a deterministic one has one) whose identity is registered already is given that state's index and its
    /// derived atoms (find of its state), so its axioms are not evaluated again: it is closed under them.
    template<GeneratedSuccessor<Kind> S>
    void find(S& successor);

    /// Interning a deterministic successor, closed under the axioms: its labeled node, its
    /// state registered unless it is already (stored as its changes to its parent's state where that is registered in
    /// the same storage), its metric, and its label interned (a borrowed one stored). The successor is consumed: its
    /// state becomes the node's. No axiom is evaluated here.
    LabeledNodeBuilder<Kind> insert(SuccessorBuilder<DeterministicTag, Kind>& successor);

    /// Interning a successor where nature acts, its outcome states closed under the axioms: those that did not fail and
    /// have no index yet registered (a state with an index is registered or was found), and its label interned. The
    /// successor is taken (urd::take): the one given is left empty, fit to be filled again.
    template<NatureEnvironment E>
    urd::builder<Successor<E, Kind>, StateRepository> insert(urd::builder<Successor<E, Kind>, StateRepository>& successor);

private:
    friend class ygg::formalism::KeyedRepository<StateRepository>;
    /// A state record unpacked into a state builder, its storages read through this repository's generic unpack_built: a
    /// registered one's (its index not set here) or one held outside, packed in its storage but not registered.
    [[nodiscard]] StateBuilderHandle<Kind> unpacked(const urd::data<State<Kind>>& record) const;

    /// A state held by its handle, shared: in a slot of its Impl that keeps it alive (share()).
    [[nodiscard]] std::shared_ptr<const urd::builder<State<Kind>, StateRepository>> shared(StateBuilderHandle<Kind> state) const;

    /// Its own parts as read; written into, likewise: its Impl's stores (state_repository.cpp).
    [[nodiscard]] OwnParts<false> own_parts() const;
    [[nodiscard]] OwnParts<true> own_parts();

    std::unique_ptr<Impl> m_impl;
};

extern template class StateRepository<GroundTag>;
extern template class StateRepository<LiftedTag>;

}

// The keyed members of the repositories' parts (their states and their storages' pools), instantiated once, in
// src/planning/state_repository.cpp (brokkr's include rule I7).
YGG_FORMALISM_PART(extern, tyr::planning::StateRepository<tyr::GroundTag>, 0, 16)
YGG_FORMALISM_PART(extern, tyr::planning::StateRepository<tyr::GroundTag>, 1, 1)
YGG_FORMALISM_PART(extern, tyr::planning::StateRepository<tyr::GroundTag>, 2, 1)
YGG_FORMALISM_PART(extern, tyr::planning::StateRepository<tyr::GroundTag>, 3, 1)
YGG_FORMALISM_PART(extern, tyr::planning::StateRepository<tyr::LiftedTag>, 0, 16)
YGG_FORMALISM_PART(extern, tyr::planning::StateRepository<tyr::LiftedTag>, 1, 1)
YGG_FORMALISM_PART(extern, tyr::planning::StateRepository<tyr::LiftedTag>, 2, 1)
YGG_FORMALISM_PART(extern, tyr::planning::StateRepository<tyr::LiftedTag>, 3, 1)

#endif
