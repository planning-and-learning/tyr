// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PARALLEL_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PARALLEL_HPP_

#include "../../../../search_metric.hpp"
#include "../repository_statistics.hpp"
#include "concepts.hpp"
#include "distributed.hpp"
#include "engine.hpp"
#include "layer_coordination.hpp"
#include "parallel_workers.hpp"
#include "sequential.hpp"
#include "state_messages.hpp"
#include "state_ownership.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_space/parallel.hpp"
#include "tyr/planning/environments/deterministic/algorithms/state_routing/dist_hash.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/states/worker_state_index.hpp"
#include "tyr/planning/strategies/goal.hpp"
#include "tyr/planning/strategies/pruning.hpp"
#include "tyr/planning/successors/successor_generator.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::planning::detail
{

template<TaskKind Kind, SearchPolicyConcept<Kind> SearchPolicy, StateRoutingPolicyConcept<Kind> StatePolicy>
    requires std::same_as<SearchTagT<SearchPolicy>, ParallelSearch>
class ParallelExecutionPolicy
{
    using BuilderPtr = StateBuilderHandle<Kind>;
    using CoordinationPolicy = ParallelLayerCoordinationPolicy<SearchPolicy>;
    using Metadata = SuccessorMetadataT<SearchPolicy>;

public:
    using SearchTag = ParallelSearch;
    static constexpr bool uses_owner_repositories = StatePolicy::uses_owner_repositories;

    /// A delivery waiting for its owner, with its state's changes from its parent's.
    struct PendingDelivery
    {
        Delivery<Kind, Metadata> delivery;
        StateDelta delta;
    };

    struct WorkerState
    {
        // Justification: guards the deliveries made to one logical worker and forms the condition-variable handshake that prevents lost wakeups.
        std::mutex mutex;
        std::condition_variable condition;
        /// The deliveries other workers made to it (under `mutex`), and those it is accepting (its own).
        urd::Store<urd::sequence<PendingDelivery>> pending;
        urd::Store<urd::sequence<PendingDelivery>> received;
        /// The deliveries other processes made to it, encoded (under `mutex`), those it is accepting, and its encoding
        /// scratch (its own).
        Bytes remote;
        Bytes remote_received;
        Bytes scratch;
        /// The delta of the remote delivery it is accepting.
        StateDelta remote_delta;
    };

    explicit ParallelExecutionPolicy(uint64_t seed) : m_state_policy(seed) {}

    template<typename Options>
    static void validate(const Options& options)
    {
        if (options.num_shared_search_workers == 0 || options.num_distributed_search_workers == 0)
            throw std::invalid_argument("Parallel search requires at least one worker in each process.");
        if (options.num_shared_search_workers * options.num_distributed_search_workers <= 1)
            throw std::invalid_argument("Parallel search requires more than one worker.");
        if (options.num_shared_search_workers * options.num_distributed_search_workers > std::numeric_limits<ygg::uint_t>::max())
            throw std::invalid_argument("Parallel search worker count exceeds the worker index range.");
        if (options.num_distributed_search_workers > 1)
        {
            // A shared state repository spans no processes.
            if (!uses_owner_repositories)
                throw std::invalid_argument("Distributed search requires distributed state ownership.");
        }
    }

    template<typename Options>
    static size_t num_workers(const Options& options) noexcept
    { return options.num_shared_search_workers; }

    template<typename Options>
    static size_t search_node_divisor(const Options& options) noexcept
    { return StatePolicy::search_node_divisor(num_workers(options)); }

    static urd::index<State<Kind>> search_node_index(urd::index<State<Kind>> state, urd::index<Worker> worker, size_t num_workers) noexcept
    { return StatePolicy::search_node_index(state, worker, num_workers); }

    template<typename Engine>
    auto prepare_start_state(Engine& engine, const StateBuilderView<Kind>& start_state)
    {
        const auto& options = *engine.m_options;
        if (options.num_distributed_search_workers > 1)
        {
            if (formalism::is_temporal(engine.m_task->task()))
                throw std::invalid_argument("Distributed search requires a task without time.");
            // ponytail: a lifted task numbers its function terms per process too; key them like atoms if needed.
            if constexpr (std::same_as<Kind, LiftedTag>)
                if (!std::ranges::empty(engine.m_task->task().domain().fluent_functions()))
                    throw std::invalid_argument("Distributed search takes no lifted task with numeric fluents.");
            m_distribution =
                std::make_unique<Distribution<Kind>>(options.num_distributed_search_workers, engine.num_workers(), message_fingerprint(*engine.m_task));
            m_state_policy.distribute(m_distribution->num_global_workers(), m_distribution->first_worker());
        }
        return m_state_policy.prepare_start_state(engine, start_state);
    }

    [[nodiscard]] bool distributed() const noexcept { return m_distribution != nullptr; }

    [[nodiscard]] bool owns_start() const noexcept { return m_state_policy.owns_start(); }

    /// The worker's index among the workers of all processes.
    [[nodiscard]] urd::index<Worker> global_worker(urd::index<Worker> worker) const noexcept
    { return urd::index<Worker>(static_cast<ygg::uint_t>((m_distribution ? m_distribution->first_worker() : 0) + static_cast<ygg::uint_t>(worker.value))); }

    void initialize_best_h(ygg::float_t value) noexcept { m_best_h_value.store(value, std::memory_order_relaxed); }

    template<typename Callback>
    bool improve_best_h(ygg::float_t value, Callback&& callback)
    {
        if (value >= m_best_h_value.load(std::memory_order_relaxed))
            return false;

        const auto lock = std::lock_guard(m_best_h_mutex);
        if (value >= m_best_h_value.load(std::memory_order_relaxed))
            return false;

        m_best_h_value.store(value, std::memory_order_relaxed);
        std::forward<Callback>(callback)();
        return true;
    }

    void start(std::optional<std::chrono::steady_clock::time_point> deadline, ygg::float_t start_priority, const OptionsT<SearchPolicy>& options)
    {
        m_status.store(SearchStatus::IN_PROGRESS, std::memory_order_relaxed);
        m_work.store(owns_start() ? 1 : 0, std::memory_order_relaxed);

        m_num_pending.store(0, std::memory_order_relaxed);
        m_collect_destination_lock_statistics = options.collect_destination_lock_statistics;
        m_coordination.start(start_priority, options, num_workers(options));
        m_deadline = deadline;
    }

    template<typename Engine>
    void invoke(Engine& engine)
    {
        try
        {
            auto threads = urd::Store<urd::sequence<std::jthread>> {};
            threads.reserve(engine.num_workers());
            for (size_t i = 0; i < engine.num_workers(); ++i)
            {
                threads.emplace_back(
                    [this, &engine, i]
                    {
                        try
                        {
                            engine.worker_loop(engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(i))));
                        }
                        catch (...)
                        {
                            record_exception(engine, std::current_exception());
                        }
                    });
            }
        }
        catch (...)
        {
            record_exception(engine, std::current_exception());
        }
        while (distributed() && !m_distribution->finished())
            if (!poll(engine))
                std::this_thread::yield();
    }

    template<typename Engine, typename WorkerData>
    bool begin_iteration(Engine&, WorkerData&) const noexcept
    { return running(); }

    bool running() const noexcept { return m_status.load(std::memory_order_acquire) == SearchStatus::IN_PROGRESS; }

    bool timed_out() const noexcept { return m_deadline && std::chrono::steady_clock::now() >= *m_deadline; }

    SearchStatus status() const noexcept { return m_status.load(std::memory_order_acquire); }

    std::optional<WorkerStateIndex<Kind>> goal() const
    {
        const auto lock = std::lock_guard(m_terminal_mutex);
        return m_goal;
    }

    std::exception_ptr exception() const
    {
        const auto lock = std::lock_guard(m_terminal_mutex);
        return m_exception;
    }

    void set_terminal(SearchStatus status)
    {
        {
            const auto lock = std::lock_guard(m_terminal_mutex);
            if (!running())
                return;
            m_status.store(status, std::memory_order_release);
        }
    }

    bool consider_goal(WorkerStateIndex<Kind> goal, ygg::float_t cost, bool terminate)
    {
        {
            const auto lock = std::lock_guard(m_terminal_mutex);
            if (!running() || cost >= m_incumbent_cost.load(std::memory_order_relaxed))
                return false;
            m_goal = goal;
            m_incumbent_cost.store(cost, std::memory_order_relaxed);
            if (terminate)
                m_status.store(SearchStatus::SOLVED, std::memory_order_release);
        }
        return true;
    }

    ygg::float_t incumbent_cost() const noexcept { return m_incumbent_cost.load(std::memory_order_relaxed); }

    template<typename Engine, typename WorkerData>
    bool can_expand_locked(Engine&, WorkerData& worker) const noexcept
    { return m_coordination.can_expand(*this, worker); }

    template<typename WorkerData, typename Callback>
    static decltype(auto) with_worker_lock(WorkerData& worker, Callback&& callback)
    {
        auto lock = std::unique_lock(worker.execution.mutex);
        const auto evaluate_unlocked = [&]<typename Evaluate>(Evaluate&& evaluate)
        {
            // Worker-local evaluation and immutable state decoding need not block receiver publication.
            lock.unlock();
            auto result = std::forward<Evaluate>(evaluate)();
            lock.lock();
            return result;
        };
        return std::forward<Callback>(callback)(evaluate_unlocked);
    }

    template<typename Engine, typename WorkerData>
    AcceptanceResult route(Engine& engine,
                           WorkerData& sender,
                           const NodeBuilderView<Kind>& source,
                           BuilderPtr target,
                           const Accumulators& accumulators,
                           const TransitionLabel<Kind>& action,
                           Metadata metadata)
    {
        const auto metric = evaluate_metric(StateContext<Kind> { source.context(), *target, accumulators });
        const auto g_value = compute_successor_g_value(metadata.source_g_value, metric, engine.m_options->cost_mode);
        if (!std::isfinite(g_value))
            throw std::runtime_error("find_solution(...): successor path cost is not finite.");

        auto target_prepared = m_state_policy.prepare_target(engine, sender, std::move(target), metric, accumulators, engine.num_workers());
        if (!target_prepared.has_value())
            return AcceptanceResult::DISCARDED;
        auto& prepared = *target_prepared;
        if (prepared.remote_rank)
            return deliver_remote(engine, sender, source, action, prepared, g_value, accumulators, metadata);
        const auto& repository =
            uses_owner_repositories ? *sender.registration_repositories[static_cast<ygg::uint_t>(prepared.owner.value)] : *sender.state_repository;
        const auto is_goal =
            sender.goal_strategy->is_dynamic_goal_satisfied(engine.start_node().state().unpack(), urd::resolve(prepared.node, repository).state().unpack());
        sender.statistics.increment_num_generated_candidates(prepared.owner != sender.index);
        auto& receiver = engine.worker(prepared.owner);
        prepared.node.metric = g_value;
        // The source and the label stay with the sender: it reports the transition, the owner what becomes of the successor.
        engine.emit_generated(sender, source, action, NodeBuilderView<Kind>(&prepared.node, &repository));
        const auto& state = *std::get<StateBuilderHandle<Kind>>(prepared.node.state);
        auto pending = PendingDelivery { { keyed_node<Kind>(state.index, g_value, accumulators), std::move(metadata), is_goal }, state.delta };

        if (!running())
            return AcceptanceResult::TERMINAL;
        // The owner releases the credit unless it opens the successor.
        retain_successor();
        m_num_pending.fetch_add(1, std::memory_order_relaxed);
        {
            const auto wait_start = m_collect_destination_lock_statistics ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point {};
            const auto lock = std::lock_guard(receiver.execution.mutex);
            const auto hold_start = m_collect_destination_lock_statistics ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point {};
            receiver.execution.pending.push_back(std::move(pending));
            if (m_collect_destination_lock_statistics)
                receiver.statistics.add_destination_lock_statistics(
                    std::chrono::duration_cast<std::chrono::nanoseconds>(hold_start - wait_start),
                    std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - hold_start));
        }
        receiver.execution.condition.notify_one();
        return AcceptanceResult::QUEUED;
    }

    /// Accepts the deliveries made to `worker`, if any: each releases its credit unless it is opened.
    template<typename Engine, typename WorkerData>
    bool receive(Engine& engine, WorkerData& worker)
    {
        if (distributed())
            poll(engine);
        auto& received = worker.execution.received;
        auto& remote = worker.execution.remote_received;
        {
            const auto lock = std::lock_guard(worker.execution.mutex);
            if (worker.execution.pending.empty() && worker.execution.remote.empty())
                return false;
            std::swap(worker.execution.pending, received);
            std::swap(worker.execution.remote, remote);
        }
        if (m_distribution)
            m_distribution->count_activity();
        m_num_pending.fetch_sub(received.size(), std::memory_order_relaxed);
        if (!remote.empty())
            receive_remote(engine, worker, remote);
        for (const auto& [delivery, delta] : received)
        {
            const auto result =
                engine.accept_successor(worker, delivery, delta, [&](const StateBuilderView<Kind>& state) { return worker.heuristic->evaluate(state); });
            if (result != AcceptanceResult::QUEUED)
                finish_expansion(engine);
        }
        received.clear();
        notify_if_stopped(engine);
        return true;
    }

    template<typename Engine, typename WorkerData, typename EmitTransition>
    std::optional<AcceptanceResult> accept_generated_goal([[maybe_unused]] Engine& engine,
                                                          WorkerData& worker,
                                                          SearchNodeT<SearchPolicy>& search_node,
                                                          const DeliveryT<Engine>& delivery,
                                                          const StateBuilderView<Kind>& state,
                                                          ygg::float_t g_value,
                                                          EmitTransition&& emit_transition)
    {
        if (!delivery.is_goal)
            return std::nullopt;

        search_node.status = SearchNodeStatus::GOAL;
        static_cast<void>(
            consider_goal(WorkerStateIndex<Kind> { global_worker(worker.index), state.pack().index() }, g_value, SearchPolicy::terminate_on_goal));
        std::forward<EmitTransition>(emit_transition)(TransitionOutcome::GOAL);
        return running() ? AcceptanceResult::DISCARDED : AcceptanceResult::TERMINAL;
    }

    template<typename Engine, typename WorkerData>
    static constexpr bool is_generated_goal(Engine&, WorkerData&, const DeliveryT<Engine>& delivery, const StateBuilderView<Kind>&) noexcept
    { return delivery.is_goal; }

    template<typename Engine>
    static void snapshot_worker_state_statistics(Engine& engine)
    { StatePolicy::snapshot_worker_state_statistics(engine); }

    template<typename Engine, typename WorkerData>
    void wait_for_work(Engine& engine, WorkerData& worker)
    { m_coordination.wait_for_work(*this, engine, worker); }

    void retain_successor() noexcept { m_work.fetch_add(1, std::memory_order_relaxed); }

    template<typename Engine>
    void finish_expansion(Engine& engine)
    {
        if (m_distribution)
            m_distribution->count_activity();
        const auto old = m_work.fetch_sub(1, std::memory_order_acq_rel);
        assert(old > 0);
        if (old != 1)
            return;
        if (distributed())
            return;  // Idle here, not done: the processes decide together.

        {
            const auto lock = std::lock_guard(m_terminal_mutex);
            if (!running())
                return;
            m_status.store(m_goal ? SearchStatus::SOLVED : SearchStatus::EXHAUSTED, std::memory_order_release);
        }
        notify_workers(engine);
    }

    template<typename Engine>
    void notify_if_stopped(Engine& engine)
    {
        if (!running())
            notify_workers(engine);
    }

    void reduce_statistics(Statistics& statistics)
    {
        if (m_distribution)
            m_distribution->reduce_statistics(statistics);
    }

    /// The plan of a distributed search, in every process.
    template<typename Engine>
    std::pair<OwnedPlanBuilderView<DeterministicTag, Kind>, OwnedNodeBuilderView<Kind>> reconstruct_solution(Engine& engine, WorkerStateIndex<Kind> goal)
    {
        const auto trajectory = m_distribution->collect_trajectory(engine, goal);
        auto& caller_repository = engine.m_workers.caller_state_repository();
        auto plan = PlanReconstructionPolicy<ParallelSearch>::extract_total_ordered_plan(engine.worker(urd::index<Worker>(0)).environment,
                                                                                         std::span<const TrajectoryNode<Kind>>(trajectory),
                                                                                         caller_repository,
                                                                                         engine.m_options->cost_mode);
        auto owned = OwnedPlanBuilderView<DeterministicTag, Kind>(std::move(plan), &caller_repository);
        auto goal_node = OwnedNodeBuilderView<Kind>(keyed_node<Kind>(owned.goal_node()), &caller_repository);
        return { std::move(owned), std::move(goal_node) };
    }

    // For the layer coordination and the communication between processes (Distribution).

    /// The work credits: the states open or being expanded and the deliveries not yet accepted.
    [[nodiscard]] size_t work() const noexcept { return m_work.load(std::memory_order_acquire); }

    /// The deliveries not yet taken by their owners.
    [[nodiscard]] size_t num_pending() const noexcept { return m_num_pending.load(std::memory_order_acquire); }

    /// Until `ready()`, a delivery to `worker` or the end of the search; false if the time ran out first. Sleeps, except in
    /// a distributed search: nothing wakes a thread when a message arrives.
    template<typename Engine, typename WorkerData, std::predicate Ready>
    bool wait(Engine& engine, WorkerData& worker, Ready ready)
    {
        auto& execution = worker.execution;
        auto lock = std::unique_lock(execution.mutex);
        const auto awake = [&] { return !running() || !execution.pending.empty() || !execution.remote.empty() || ready(); };
        if (distributed())
        {
            while (!awake())
            {
                lock.unlock();
                if (timed_out())
                    return false;
                if (!poll(engine))
                    std::this_thread::yield();
                lock.lock();
            }
            return true;
        }
        if (m_deadline)
            return execution.condition.wait_until(lock, *m_deadline, awake);
        execution.condition.wait(lock, awake);
        return true;
    }

    template<typename Engine>
    void notify_workers(Engine& engine)
    {
        for (size_t i = 0; i < engine.num_workers(); ++i)
        {
            auto& execution = engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(i))).execution;
            const auto lock = std::lock_guard(execution.mutex);
            execution.condition.notify_all();
        }
    }

    /// Ends the search with `status` unless it has ended.
    template<typename Engine>
    void stop(Engine& engine, SearchStatus status)
    {
        set_terminal(status);
        notify_workers(engine);
    }

    /// The processes' common verdict, overriding this process's.
    template<typename Engine>
    void finish(Engine& engine, SearchStatus status, std::optional<std::pair<WorkerStateIndex<Kind>, ygg::float_t>> goal)
    {
        {
            const auto lock = std::lock_guard(m_terminal_mutex);
            m_status.store(status, std::memory_order_release);
            if (goal)
            {
                m_goal = goal->first;
                m_incumbent_cost.store(goal->second, std::memory_order_relaxed);
            }
        }
        notify_workers(engine);
    }

    template<typename Engine>
    void advance_layer(Engine& engine, ygg::float_t priority)
    {
        m_coordination.advance(engine, priority);
        notify_workers(engine);
    }

    /// This process with nothing to accept and, per its coordination, nothing to expand.
    std::optional<ProcessIdle> idle()
    {
        if (num_pending() != 0)
            return std::nullopt;
        return m_coordination.idle(*this);
    }

    /// Hands each delivery another process made to its worker, holding a work credit until it is accepted; how many.
    template<typename Engine>
    size_t dispatch(Engine& engine, const Bytes& bytes)
    {
        auto count = size_t { 0 };
        auto in = std::span<const std::byte>(bytes);
        while (!in.empty())
        {
            auto record = in;
            const auto header = read_bytes<RemoteDelivery>(record);
            ++count;
            if (running())
            {
                auto& worker = engine.worker(header.owner);
                retain_successor();
                m_num_pending.fetch_add(1, std::memory_order_relaxed);
                {
                    const auto lock = std::lock_guard(worker.execution.mutex);
                    worker.execution.remote.insert(worker.execution.remote.end(), in.begin(), in.begin() + header.length);
                }
                worker.execution.condition.notify_one();
            }
            in = in.subspan(header.length);
        }
        return count;
    }

private:
    /// A successor sent to the process owning it: this, then its state and its state's delta (state_messages.hpp).
    struct RemoteDelivery
    {
        /// In bytes, with this and what follows it.
        ygg::uint_t length {};
        /// The worker owning it, in its process.
        urd::index<Worker> owner;
        ygg::float_t g_value {};
        Accumulators accumulators;
        Metadata metadata;
    };

    /// Takes a step of the communication with the other processes; whether anything happened.
    template<typename Engine>
    bool poll(Engine& engine) noexcept
    {
        try
        {
            return m_distribution->poll(*this, engine);
        }
        catch (...)
        {
            // The other processes wait for this one in their rounds.
            MpiTransport::abort();
        }
    }

    template<typename Engine>
    void record_exception(Engine& engine, std::exception_ptr exception)
    {
        {
            const auto lock = std::lock_guard(m_terminal_mutex);
            if (!m_exception)
                m_exception = std::move(exception);
            m_status.store(SearchStatus::FAILED, std::memory_order_release);
        }
        notify_workers(engine);
    }

    /// Sends a successor another process owns.
    template<typename Engine, typename WorkerData, typename PreparedTarget>
    AcceptanceResult deliver_remote(Engine& engine,
                                    WorkerData& sender,
                                    const NodeBuilderView<Kind>& source,
                                    const TransitionLabel<Kind>& action,
                                    PreparedTarget& prepared,
                                    ygg::float_t g_value,
                                    const Accumulators& accumulators,
                                    const Metadata& metadata)
    {
        const auto& repository = *sender.state_repository;
        sender.statistics.increment_num_generated_candidates(true);
        prepared.node.metric = g_value;
        // ponytail: reported before its owner registers it, which can find it cannot happen.
        engine.emit_generated(sender, source, action, NodeBuilderView<Kind>(&prepared.node, &repository));
        if (!running())
            return AcceptanceResult::TERMINAL;

        auto& bytes = sender.execution.scratch;
        bytes.clear();
        append_bytes(bytes, RemoteDelivery { 0, prepared.owner, g_value, accumulators, metadata });
        const auto& state = *std::get<StateBuilderHandle<Kind>>(prepared.node.state);
        encode_state<Kind>(bytes, urd::resolve(state, repository));
        encode_delta<Kind>(bytes, state.delta, *repository.task());
        write_bytes(bytes, offsetof(RemoteDelivery, length), static_cast<ygg::uint_t>(bytes.size()));
        m_distribution->send(*prepared.remote_rank, bytes);
        return AcceptanceResult::QUEUED;
    }

    /// Accepts the deliveries of other processes: each state registered in the worker's repository (its derived atoms
    /// evaluated), then accepted as a local delivery.
    template<typename Engine, typename WorkerData>
    void receive_remote(Engine& engine, WorkerData& worker, Bytes& bytes)
    {
        auto in = std::span<const std::byte>(bytes);
        while (!in.empty())
        {
            m_num_pending.fetch_sub(1, std::memory_order_relaxed);
            const auto header = read_bytes<RemoteDelivery>(in);
            auto state = worker.state_repository->state_builder();
            decode_state<Kind>(in, *state, *worker.state_repository, worker.builder);
            auto& delta = worker.execution.remote_delta;
            decode_delta<Kind>(in, delta, *worker.state_repository->task(), worker.builder);
            if (!detail::register_successor_state(*worker.successor_generator, *worker.state_repository, *worker.axiom_evaluator, *state))
            {
                finish_expansion(engine);
                continue;
            }
            const auto view = urd::resolve(*state, *worker.state_repository);
            const auto is_goal = worker.goal_strategy->is_dynamic_goal_satisfied(engine.start_node().state().unpack(), view.unpack());
            const auto delivery =
                Delivery<Kind, Metadata> { keyed_node<Kind>(view.pack().index(), header.g_value, header.accumulators), header.metadata, is_goal };
            const auto result = engine.accept_successor(worker,
                                                        delivery,
                                                        delta,
                                                        [&](const StateBuilderView<Kind>& successor) { return worker.heuristic->evaluate(successor); });
            if (result != AcceptanceResult::QUEUED)
                finish_expansion(engine);
        }
        bytes.clear();
    }

    StatePolicy m_state_policy;
    [[no_unique_address]] CoordinationPolicy m_coordination;
    std::optional<std::chrono::steady_clock::time_point> m_deadline;
    // A worker mutex may be followed by either mutex below. Both are released before acquiring or notifying worker mutexes; two worker mutexes are never
    // held together.
    // Justification: makes comparison, replacement, and the corresponding root callback one best-heuristic update.
    mutable std::mutex m_best_h_mutex;
    // Justification: publishes terminal status, incumbent, goal identity, and exceptions as coherent search-wide state.
    mutable std::mutex m_terminal_mutex;
    std::atomic<SearchStatus> m_status { SearchStatus::IN_PROGRESS };
    std::atomic<size_t> m_work { 0 };
    std::atomic<size_t> m_num_pending { 0 };
    std::atomic<ygg::float_t> m_best_h_value { std::numeric_limits<ygg::float_t>::infinity() };
    std::atomic<ygg::float_t> m_incumbent_cost { std::numeric_limits<ygg::float_t>::infinity() };
    bool m_collect_destination_lock_statistics { false };
    std::optional<WorkerStateIndex<Kind>> m_goal;
    std::exception_ptr m_exception;
    std::unique_ptr<Distribution<Kind>> m_distribution;
};

/// Runs search policy Policy (A*, GBFS, BrFS) sequentially or, with more than one worker, in parallel; name prefixes
/// errors. A temporal plan gets its schedule.
template<template<TaskKind, SearchKind> class Policy, TaskKind Kind>
SearchResult<Kind> find_solution(Environment<DeterministicTag, Kind>& environment,
                                 Heuristic<Kind>& heuristic,
                                 const OptionsT<Policy<Kind, SequentialSearch>>& options,
                                 std::string_view name)
{
    if (options.num_shared_search_workers == 0)
        throw std::invalid_argument(std::string(name) + "::find_solution(...): num_shared_search_workers must be greater than zero.");
    if constexpr (Policy<Kind, SequentialSearch>::orders_by_metric)
        require_search_metric(*environment.successor_generator()->task(), name);

    if (options.num_shared_search_workers == 1 && options.num_distributed_search_workers == 1)
    {
        using Search = Policy<Kind, SequentialSearch>;
        return SearchEngine<Kind, Search, SequentialExecutionPolicy<Kind, Search>>::find_solution(environment, heuristic, options);
    }

    using Search = Policy<Kind, ParallelSearch>;
    const auto run = [&]<typename Routing>
    { return SearchEngine<Kind, Search, ParallelExecutionPolicy<Kind, Search, Routing>>::find_solution(environment, heuristic, options); };

    if (options.state_ownership == StateOwnership::SHARED)
        return run.template operator()<SharedStatePolicy<Kind>>();

    switch (options.dist_hash_mode)
    {
        case DistHashMode::RANDOM:
            return run.template operator()<HashDistributedStatePolicy<Kind, RandomDistHashTag>>();
    }
    throw std::invalid_argument(std::string(name) + "::find_solution(...): unknown distribution hash mode.");
}

}

#endif
