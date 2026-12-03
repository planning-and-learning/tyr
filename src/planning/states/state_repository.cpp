// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_builder.hpp"
#include "tyr/planning/environments/general/successors/successor_builder.hpp"
#include "tyr/planning/environments/successors/successor_builder.hpp"
#include "tyr/planning/nodes/node_builder.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/storages/policies/config.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"
#include "tyr/planning/states/successor_hint.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <atomic>
#include <cassert>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>
#include <urd/elements/children.hpp>
#include <urd/elements/less.hpp>
#include <urd/elements/view.hpp>
#include <urd/repr/records/records.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/formalism/builder_impl.hpp>
#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/keyed_impl.hpp>
#include <yggdrasil/formalism/part_instantiations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>
#include <yggdrasil/formalism/row_view.hpp>

// The formalism builder an evaluator holds is constructed and destroyed here, where builder_impl.hpp (for the state
// builders below) makes its definitions visible: declared extern, as repository_builder.cpp instantiates them (brokkr's
// template rule T3).
YGG_FORMALISM_BUILDER_MEMBERS(extern, tyr::formalism::Builder)

namespace tyr::planning
{
namespace
{

/// Identifies the storage cohorts of a task kind; repositories share storage iff their identities match.
template<TaskKind Kind>
ygg::uint_t next_state_storage_identity() noexcept
{
    static auto next = std::atomic<ygg::uint_t> { 0 };
    return next.fetch_add(1, std::memory_order_relaxed);
}

void insert_initial_fluent_facts(const Task<GroundTag>& task, urd::builder<State<GroundTag>, StateRepository<GroundTag>>& state)
{
    for (const auto fact : task.task().fluent_facts())
        state.set(fact);
}

void insert_initial_fluent_facts(const Task<LiftedTag>& task, urd::builder<State<LiftedTag>, StateRepository<LiftedTag>>& state)
{
    for (const auto atom : task.task().template atoms<formalism::FluentTag>())
        state.set(task.fdr_context()->fact(atom));
}

void prepare_builder(const Task<GroundTag>& task, urd::builder<State<GroundTag>, StateRepository<GroundTag>>& state)
{
    state.clear();
    state.resize_fluent_facts(task.task().fluent_variables().size());
}

void prepare_builder(const Task<LiftedTag>&, urd::builder<State<LiftedTag>, StateRepository<LiftedTag>>& state) { state.clear(); }

}

template<TaskKind Kind>
struct StateRepository<Kind>::Impl
{
    /// What a cohort of workers shares: its states' records and its storages' pools (thread-safe: a private repository
    /// is a cohort of one; ponytail: it pays the pools' locks, single-threaded pools if that ever shows in a profile).
    struct Storage
    {
        explicit Storage(const Task<Kind>& task) :
            identity(next_state_storage_identity<Kind>()),
            context(task),
            records(),
            symbols(std::make_shared<StateSymbolRepository>(task.repository()))
        {
        }

        ygg::uint_t identity;
        StateStorageContext<Kind, StateStoragePolicyTag, true> context;
        typename StateRepository<Kind>::Symbols records;
        /// Its states' timelines.
        std::shared_ptr<StateSymbolRepository> symbols;
    };

    /// A worker's own: the stores of its storages over the shared pools (their scratch buffers its own), and its builder
    /// storage.
    struct Evaluator
    {
        explicit Evaluator(std::shared_ptr<Storage> storage_) :
            storage(std::move(storage_)),
            fact_repository(storage->context),
            atom_repository(storage->context),
            numeric_repository(storage->context),
            builders(),
            buffers()
        {
        }

        std::shared_ptr<Storage> storage;
        StoragePool<FactStorage<Kind>> fact_repository;
        StoragePool<AtomStorage<Kind>> atom_repository;
        StoragePool<NumericStorage<Kind>> numeric_repository;
        /// The builders of states, successors, plans and their parts (StateRepositoryBuilderTypes), and the scratch records
        /// they are interned through.
        StateRepositoryBuilderStorage<Kind> builders;
        /// Its scratch outside a successor generator (StateRepositoryBuffers).
        StateRepositoryBuffers<Kind> buffers;
        /// The slots of its shared states' handles (urd::share), their control blocks pooled with them. After
        /// `builders`: a slot's state is a builder of theirs.
        urd::Store<urd::slots<StateBuilderHandle<Kind>>> shared_states;
    };

    Impl(ygg::uint_t index_, TaskPtr<Kind> task_, bool concurrent_, std::shared_ptr<Storage> storage, std::shared_ptr<std::atomic<ygg::uint_t>> next_index_) :
        index(index_),
        next_index(std::move(next_index_)),
        task(std::move(task_)),
        concurrent(concurrent_),
        evaluator(std::move(storage))
    {
    }

    ygg::uint_t index;
    std::shared_ptr<std::atomic<ygg::uint_t>> next_index;
    TaskPtr<Kind> task;
    /// Whether its workers share its storage (make_worker): else each worker has storage of its own.
    bool concurrent;
    Evaluator evaluator;
};

/// The root of a cohort is worker 0; make_worker numbers the others.
template<TaskKind Kind>
StateRepository<Kind>::StateRepository(const TaskPtr<Kind>& task, bool concurrent) :
    StateRepository(std::make_unique<Impl>(0, task, concurrent, std::make_shared<typename Impl::Storage>(*task), std::make_shared<std::atomic<ygg::uint_t>>(1)))
{
}

template<TaskKind Kind>
StateRepository<Kind>::StateRepository(std::unique_ptr<Impl> impl) :
    ygg::formalism::Nests<StateRepository<Kind>, ygg::formalism::Nested<StateSymbolRepository>>(impl->evaluator.storage->symbols),
    m_impl(std::move(impl))
{
}

template<TaskKind Kind>
auto StateRepository<Kind>::own_parts() const -> OwnParts<false>
{
    const auto& evaluator = m_impl->evaluator;
    return { { *this, evaluator.storage->records },
             { *this, evaluator.fact_repository },
             { *this, evaluator.atom_repository },
             { *this, evaluator.numeric_repository } };
}

template<TaskKind Kind>
auto StateRepository<Kind>::own_parts() -> OwnParts<true>
{
    auto& evaluator = m_impl->evaluator;
    return { { *this, evaluator.storage->records },
             { *this, evaluator.fact_repository },
             { *this, evaluator.atom_repository },
             { *this, evaluator.numeric_repository } };
}

template<TaskKind Kind>
StateRepositoryPtr<Kind> StateRepository<Kind>::create(const TaskPtr<Kind>& task, bool concurrent)
{ return StateRepositoryPtr<Kind>(new StateRepository<Kind>(task, concurrent)); }

template<TaskKind Kind>
StateRepository<Kind>::~StateRepository() = default;

template<TaskKind Kind>
StateRepositoryPtr<Kind> StateRepository<Kind>::make_worker() const
{
    const auto index = m_impl->next_index->fetch_add(1, std::memory_order_relaxed);
    auto storage = m_impl->concurrent ? m_impl->evaluator.storage : std::make_shared<typename Impl::Storage>(*m_impl->task);
    return StateRepositoryPtr<Kind>(
        new StateRepository<Kind>(std::make_unique<Impl>(index, m_impl->task, m_impl->concurrent, std::move(storage), m_impl->next_index)));
}

template<TaskKind Kind>
StateRepositoryBuilderStorage<Kind>& StateRepository<Kind>::builders() const
{ return m_impl->evaluator.builders; }

template<TaskKind Kind>
StateRepositoryBuffers<Kind>& StateRepository<Kind>::buffers() const
{ return m_impl->evaluator.buffers; }


template<TaskKind Kind>
size_t StateRepository<Kind>::memory_usage() const noexcept
{
    const auto& storage = *m_impl->evaluator.storage;
    return storage.context.memory_usage() + urd::memory_usage(storage.records.template get<State<Kind>>());
}

template<TaskKind Kind>
const TaskPtr<Kind>& StateRepository<Kind>::task() const noexcept
{ return m_impl->task; }

template<TaskKind Kind>
bool StateRepository<Kind>::shares_storage_with(const StateRepository& other) const noexcept
{ return m_impl->evaluator.storage == other.m_impl->evaluator.storage; }

template<TaskKind Kind>
bool StateRepository<Kind>::is_concurrent() const noexcept
{ return m_impl->concurrent; }

template<TaskKind Kind>
ygg::uint_t StateRepository<Kind>::worker_index() const noexcept
{ return m_impl->index; }

template<TaskKind Kind>
std::size_t StateRepository<Kind>::layer() const noexcept
{ return m_impl->evaluator.storage->identity; }

template<TaskKind Kind>
std::shared_ptr<const urd::builder<State<Kind>, StateRepository<Kind>>> StateRepository<Kind>::unpack(urd::index<State<Kind>> state) const
{ return shared(registered_state(state)); }

template<TaskKind Kind>
std::shared_ptr<const urd::builder<State<Kind>, StateRepository<Kind>>> StateRepository<Kind>::unpack(const urd::data<State<Kind>>& record) const
{ return shared(unpacked(record)); }

template<TaskKind Kind>
std::shared_ptr<const urd::builder<Node<Kind>, StateRepository<Kind>>> StateRepository<Kind>::unpack(urd::index<Node<Kind>> node) const
{
    const auto& record = *(*this)[node];
    return std::make_shared<const urd::builder<Node<Kind>, StateRepository<Kind>>>(
        urd::builder<Node<Kind>, StateRepository<Kind>> { .index = node,
                                                          .state = registered_state(record.state),
                                                          .metric = record.metric,
                                                          .total_cost = record.total_cost,
                                                          .total_time = record.total_time });
}

template<TaskKind Kind>
std::shared_ptr<const urd::builder<Node<Kind>, StateRepository<Kind>>> StateRepository<Kind>::unpack(const urd::data<Node<Kind>>& record) const
{
    // ponytail: one allocation per unpacked node; pool them as states are (shared()) if unpacking nodes becomes hot.
    return std::make_shared<const urd::builder<Node<Kind>, StateRepository<Kind>>>(
        urd::builder<Node<Kind>, StateRepository<Kind>> { .index = record.index,
                                                          .state = registered_state(record.state),
                                                          .metric = record.metric,
                                                          .total_cost = record.total_cost,
                                                          .total_time = record.total_time });
}

template<TaskKind Kind>
std::shared_ptr<const urd::builder<State<Kind>, StateRepository<Kind>>> StateRepository<Kind>::shared(StateBuilderHandle<Kind> state) const
{
    // The handle in a slot that keeps the repository alive: the builder goes back to its pool with the last copy,
    // before the repository goes.
    return urd::share(m_impl->evaluator.shared_states, std::move(state), this->shared_from_this());
}

namespace
{
/// What the pools store `state` as changes to: its parent and its changes, where the parent is registered in
/// `repository`'s storage (its pools hold the parent's parts). None otherwise: it is stored whole.
template<TaskKind Kind>
std::optional<SuccessorHint<Kind>> parent_hint(const urd::builder<State<Kind>, StateRepository<Kind>>& state, const StateRepository<Kind>& repository)
{
    if (!state.parent.has_value())
        return std::nullopt;
    const auto& parent = *state.parent;
    const auto index = parent.pack().index();
    if (index.is_none() || !parent.context().shares_storage_with(repository))
        return std::nullopt;
    return SuccessorHint<Kind> { &*repository[index], &urd::record(parent), &state.delta };
}
}

template<TaskKind Kind>
std::optional<StateView<Kind>> StateRepository<Kind>::find(urd::builder<State<Kind>, StateRepository>& state)
{
    const auto hint = parent_hint(state, *this);
    auto found = hint.has_value() ? this->find(state, builders(), *hint) : this->find(state, builders());
    if (found.has_value())
        state.parent.reset();
    return found;
}

template<TaskKind Kind>
std::pair<StateView<Kind>, bool> StateRepository<Kind>::insert(urd::builder<State<Kind>, StateRepository>& state)
{
    const auto hint = parent_hint(state, *this);
    auto inserted = hint.has_value() ? this->insert(state, builders(), *hint) : this->insert(state, builders());
    state.parent.reset();
    return inserted;
}

namespace
{
/// A state registered with every step: looked up, closed under the axioms where it is new, and registered.
template<TaskKind Kind>
void register_closed(StateRepository<Kind>& repository, AxiomEvaluator<Kind>& axiom_evaluator, urd::builder<State<Kind>, StateRepository<Kind>>& state)
{
    if (!repository.find(state).has_value())
    {
        axiom_evaluator.extend(state, repository);
        repository.insert(state);
    }
}

template<TaskKind Kind>
void check_task(const StateRepository<Kind>& repository, const AxiomEvaluator<Kind>& axiom_evaluator)
{
    if (axiom_evaluator.task() != repository.task())
        throw std::invalid_argument("state repository: the axiom evaluator belongs to a different task.");
}
}  // namespace

template<TaskKind Kind>
StateBuilderHandle<Kind> StateRepository<Kind>::state_builder() const
{
    auto state = ygg::formalism::checkout<State<Kind>>(builders());
    prepare_builder(*task(), *state);
    return state;
}

template<TaskKind Kind>
StateBuilderHandle<Kind> StateRepository<Kind>::insert(const StateBuilderView<Kind>& source)
{
    if (source.context().task().get() != task().get())
        throw std::invalid_argument("insert(...): source state belongs to a different task.");
    auto state = state_builder();
    state->assign(source);
    state->index = {};
    this->insert(*state, builders());
    return state;
}

template<TaskKind Kind>
StateBuilderHandle<Kind> StateRepository<Kind>::initial_state(AxiomEvaluator<Kind>& axiom_evaluator)
{
    const auto& planning_task = *task();
    auto state = state_builder();
    insert_initial_fluent_facts(planning_task, *state);
    for (const auto fterm_value : planning_task.task().template fterm_values<formalism::FluentTag>())
        state->set(fterm_value.fterm().index(), fterm_value.value());
    check_task(*this, axiom_evaluator);
    register_closed(*this, axiom_evaluator, *state);
    return state;
}

template<TaskKind Kind>
StateBuilderHandle<Kind> StateRepository<Kind>::create_state(
    AxiomEvaluator<Kind>& axiom_evaluator,
    const urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>>& fluent_facts,
    const urd::Store<urd::sequence<std::pair<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>, ygg::float_t>>>& fterm_values)
{
    auto state = state_builder();
    for (const auto& fact : fluent_facts)
        state->set(fact);
    for (const auto& [fterm, value] : fterm_values)
        state->set(fterm, value);
    check_task(*this, axiom_evaluator);
    register_closed(*this, axiom_evaluator, *state);
    return state;
}

template<TaskKind Kind>
template<urd::ViewOf<formalism::FDRFact<formalism::FluentTag>> FactView>
StateBuilderHandle<Kind>
StateRepository<Kind>::create_state(AxiomEvaluator<Kind>& axiom_evaluator,
                                    const urd::Store<urd::sequence<FactView>>& fluent_facts,
                                    const urd::Store<urd::sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>>& fterm_values)
{
    auto state = state_builder();
    for (const auto& fact : fluent_facts)
        state->set(fact);
    for (const auto& [fterm, value] : fterm_values)
        state->set(fterm.index(), value);
    check_task(*this, axiom_evaluator);
    register_closed(*this, axiom_evaluator, *state);
    return state;
}

template<TaskKind Kind>
StateBuilderHandle<Kind> StateRepository<Kind>::unpacked(const urd::data<State<Kind>>& record) const
{
    auto state = state_builder();
    urd::build_from(urd::borrowed_view<State<Kind>, StateRepository<Kind>>(&record, this), *state);
    return state;
}

template<TaskKind Kind>
StateBuilderHandle<Kind> StateRepository<Kind>::registered_state(urd::index<State<Kind>> state) const
{
    auto builder = unpacked(*(*this)[state]);
    builder->set(state);
    return builder;
}

template<TaskKind Kind>
SharedStateBuilderView<Kind> StateRepository<Kind>::share(StateBuilderHandle<Kind> state) const
{ return SharedStateBuilderView<Kind>(shared(std::move(state)), this); }

template StateBuilderHandle<GroundTag>
StateRepository<GroundTag>::create_state(AxiomEvaluator<GroundTag>&,
                                         const urd::Store<urd::sequence<formalism::FDRFactView<formalism::FluentTag>>>&,
                                         const urd::Store<urd::sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>>&);

template StateBuilderHandle<GroundTag>
StateRepository<GroundTag>::create_state(AxiomEvaluator<GroundTag>&,
                                         const urd::Store<urd::sequence<urd::owning_view<formalism::FDRFact<formalism::FluentTag>, formalism::Repository>>>&,
                                         const urd::Store<urd::sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>>&);

template StateBuilderHandle<LiftedTag>
StateRepository<LiftedTag>::create_state(AxiomEvaluator<LiftedTag>&,
                                         const urd::Store<urd::sequence<formalism::FDRFactView<formalism::FluentTag>>>&,
                                         const urd::Store<urd::sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>>&);

template StateBuilderHandle<LiftedTag>
StateRepository<LiftedTag>::create_state(AxiomEvaluator<LiftedTag>&,
                                         const urd::Store<urd::sequence<urd::owning_view<formalism::FDRFact<formalism::FluentTag>, formalism::Repository>>>&,
                                         const urd::Store<urd::sequence<formalism::FunctionTermViewValuePair<GroundTag, formalism::FluentTag>>>&);

template class StateRepository<GroundTag>;
template class StateRepository<LiftedTag>;

/// The keyed members of the repositories' parts: their states, and their storages' pools.
using GroundStateRepository = StateRepository<GroundTag>;
using LiftedStateRepository = StateRepository<LiftedTag>;

}

YGG_FORMALISM_BUILDER(, tyr::planning::StateRepositoryBuilderStorage<tyr::GroundTag>, 18)
YGG_FORMALISM_BUILDER(, tyr::planning::StateRepositoryBuilderStorage<tyr::LiftedTag>, 18)
YGG_FORMALISM_PART(, tyr::planning::GroundStateRepository, 0, 16)
YGG_FORMALISM_PART(, tyr::planning::GroundStateRepository, 1, 1)
YGG_FORMALISM_PART(, tyr::planning::GroundStateRepository, 2, 1)
YGG_FORMALISM_PART(, tyr::planning::GroundStateRepository, 3, 1)
YGG_FORMALISM_PART(, tyr::planning::LiftedStateRepository, 0, 16)
YGG_FORMALISM_PART(, tyr::planning::LiftedStateRepository, 1, 1)
YGG_FORMALISM_PART(, tyr::planning::LiftedStateRepository, 2, 1)
YGG_FORMALISM_PART(, tyr::planning::LiftedStateRepository, 3, 1)
