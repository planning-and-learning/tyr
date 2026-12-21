// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PARALLEL_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PARALLEL_HPP_

#include "../../../../search_metric.hpp"
#include "../repository_statistics.hpp"
#include "concepts.hpp"
#include "engine.hpp"
#include "sequential.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_space/parallel.hpp"
#include "tyr/planning/environments/deterministic/algorithms/state_routing/dist_hash.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/states/worker_state_index.hpp"
#include "tyr/planning/strategies/goal.hpp"
#include "tyr/planning/strategies/pruning.hpp"
#include "tyr/planning/successors/successor_generator.hpp"

#include <algorithm>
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

template<TaskKind Kind, typename HashKind>
class HashDistributedStatePolicy
{
    using BuilderPtr = StateBuilderHandle<Kind>;

public:
    static constexpr bool uses_owner_repositories = true;

    struct PreparedTarget
    {
        urd::index<Worker> owner;
        NodeBuilder<Kind> node;
    };

    explicit HashDistributedStatePolicy(uint64_t seed) : m_dist_hash(seed) {}

    template<typename Engine>
    std::pair<urd::index<Worker>, StateBuilderHandle<Kind>> prepare_start_state(Engine& engine, const StateBuilderView<Kind>& start_state)
    {
        m_dist_hash.initialize(start_state);
        const auto owner = m_dist_hash.owner(start_state, engine.num_workers());
        auto& worker = engine.worker(owner);
        return { owner, worker.state_repository->insert(start_state) };
    }

    template<typename Engine, typename WorkerData>
    std::optional<PreparedTarget> prepare_target([[maybe_unused]] Engine& engine,
                                                 WorkerData& sender,
                                                 BuilderPtr target,
                                                 ygg::float_t metric,
                                                 const Accumulators& accumulators,
                                                 size_t num_workers)
    {
        const auto owner = m_dist_hash.owner(urd::resolve(*target, *sender.state_repository), num_workers);
        const auto owner_index = static_cast<size_t>(static_cast<ygg::uint_t>(owner.value));
        assert(owner_index < sender.registration_repositories.size());
        auto& repository = *sender.registration_repositories[owner_index];
        if (owner != sender.index)
        {
            auto receiver_target = repository.state_builder();
            std::swap(*receiver_target, *target);
            target = std::move(receiver_target);
            // Its timeline's children are keys of the sender's symbols: where the owner's are others, built again and
            // interned there.
            if (!repository.shares_storage_with(*sender.state_repository))
            {
                auto& timeline = urd::built(target->timeline);
                build(timeline, sender.state_repository->template get<StateSymbolRepository>(), repository.builders());
                intern(timeline, repository.template get<StateSymbolRepository>(), repository.builders());
            }
        }

        if (!detail::register_successor_state(*sender.successor_generator, repository, *sender.axiom_evaluator, *target))
            return std::nullopt;
        assert(repository.shares_storage_with(*engine.worker(owner).state_repository));
        return PreparedTarget {
            owner,
            NodeBuilder<Kind> { .state = std::move(target), .metric = metric, .total_cost = accumulators.total_cost, .total_time = accumulators.total_time }
        };
    }

    static size_t search_node_divisor(size_t) noexcept { return 1; }

    static urd::index<State<Kind>> search_node_index(urd::index<State<Kind>> state, urd::index<Worker>, size_t) noexcept { return state; }

    template<typename Engine>
    static void snapshot_worker_state_statistics(Engine& engine)
    {
        for (size_t i = 0; i < engine.num_workers(); ++i)
        {
            auto& worker = engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(i)));
            detail::snapshot_state_repository_statistics(*worker.state_repository, worker.statistics);
        }
    }

private:
    DistHash<Kind, HashKind> m_dist_hash;
};

template<TaskKind Kind>
class SharedStatePolicy
{
    using BuilderPtr = StateBuilderHandle<Kind>;

public:
    static constexpr bool uses_owner_repositories = false;

    struct PreparedTarget
    {
        urd::index<Worker> owner;
        NodeBuilder<Kind> node;
    };

    explicit SharedStatePolicy(uint64_t) noexcept {}

    template<typename Engine>
    static std::pair<urd::index<Worker>, StateBuilderHandle<Kind>> prepare_start_state(Engine& engine, const StateBuilderView<Kind>& start_state)
    {
        const auto start_owner = SharedStatePolicy::owner(start_state.pack().index(), engine.num_workers());
        return { start_owner, start_state.context().registered_state(start_state.pack().index()) };
    }

    static urd::index<Worker> owner(urd::index<State<Kind>> state, size_t num_workers) noexcept
    {
        assert(num_workers > 0);
        return urd::index<Worker>(static_cast<ygg::uint_t>(static_cast<ygg::uint_t>(state.value) % num_workers));
    }

    template<typename Engine, typename WorkerData>
    static std::optional<PreparedTarget>
    prepare_target(Engine&, WorkerData& worker, BuilderPtr target, ygg::float_t metric, const Accumulators& accumulators, size_t num_workers)
    {
        if (!detail::register_successor_state(*worker.successor_generator, *worker.state_repository, *worker.axiom_evaluator, *target))
            return std::nullopt;
        const auto state_owner = owner(target->index, num_workers);
        return PreparedTarget {
            state_owner,
            NodeBuilder<Kind> { .state = std::move(target), .metric = metric, .total_cost = accumulators.total_cost, .total_time = accumulators.total_time }
        };
    }

    static size_t search_node_divisor(size_t num_workers) noexcept { return num_workers; }

    static urd::index<State<Kind>> search_node_index(urd::index<State<Kind>> state, [[maybe_unused]] urd::index<Worker> worker, size_t num_workers) noexcept
    {
        assert(owner(state, num_workers) == worker);
        return urd::index<State<Kind>>(static_cast<ygg::uint_t>(static_cast<ygg::uint_t>(state.value) / num_workers));
    }

    static uint64_t owned_state_count(uint64_t num_states, urd::index<Worker> worker, size_t num_workers) noexcept
    {
        const auto worker_index = static_cast<uint64_t>(static_cast<ygg::uint_t>(worker.value));
        const auto worker_count = static_cast<uint64_t>(num_workers);
        return num_states <= worker_index ? uint64_t { 0 } : 1 + (num_states - 1 - worker_index) / worker_count;
    }

    template<typename Engine>
    static void snapshot_worker_state_statistics(Engine& engine)
    {
        const auto& repository = *engine.worker(urd::index<Worker>(0)).state_repository;
        const auto num_states = repository.template size<State<Kind>>();
        const auto memory_usage = repository.memory_usage();
        for (size_t i = 0; i < engine.num_workers(); ++i)
        {
            auto& worker = engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(i)));
            worker.statistics.set_num_registered_states(owned_state_count(num_states, worker.index, engine.num_workers()));
            worker.statistics.set_state_storage_memory_usage(i == 0 ? memory_usage : 0);
        }
    }
};

template<typename SearchPolicy, bool = SearchPolicy::supports_priority_layer_synchronization>
class ParallelLayerCoordinationPolicy;

template<typename SearchPolicy>
class ParallelLayerCoordinationPolicy<SearchPolicy, false>
{
public:
    void start(ygg::float_t, const OptionsT<SearchPolicy>&, size_t) noexcept {}

    template<typename ExecutionPolicy, typename WorkerData>
    static bool can_expand(const ExecutionPolicy&, const WorkerData& worker) noexcept
    { return !worker.search.empty(); }

    template<typename ExecutionPolicy, typename Engine, typename WorkerData>
    static void wait_for_work(ExecutionPolicy& execution, Engine& engine, WorkerData& worker)
    { execution.wait_for_open(engine, worker); }
};

template<typename SearchPolicy>
class ParallelLayerCoordinationPolicy<SearchPolicy, true>
{
public:
    void start(ygg::float_t start_priority, const OptionsT<SearchPolicy>& options, size_t num_workers)
    {
        m_synchronize_priority_layers = SearchPolicy::synchronize_priority_layers(options);
        m_active_priority.store(start_priority, std::memory_order_relaxed);
        m_layer_generation.store(0, std::memory_order_relaxed);
        m_waiting_workers.clear();
        m_waiting_workers.reserve(num_workers);
    }

    template<typename ExecutionPolicy, typename WorkerData>
    bool can_expand(const ExecutionPolicy& execution, const WorkerData& worker) const noexcept
    {
        if (!m_synchronize_priority_layers)
            return !worker.search.empty();

        const auto min_priority = worker.search.min_priority();
        const auto incumbent = execution.incumbent_cost();
        return min_priority <= m_active_priority.load(std::memory_order_acquire)
               && (incumbent == std::numeric_limits<ygg::float_t>::infinity() || min_priority < incumbent);
    }

    template<typename ExecutionPolicy, typename Engine, typename WorkerData>
    void wait_for_work(ExecutionPolicy& execution, Engine& engine, WorkerData& worker)
    {
        if (m_synchronize_priority_layers)
            wait_for_priority_layer(execution, engine, worker);
        else
            execution.wait_for_open(engine, worker);
    }

private:
    template<typename ExecutionPolicy, typename Engine, typename WorkerData>
    void wait_for_priority_layer(ExecutionPolicy& execution, Engine& engine, WorkerData& worker)
    {
        auto generation = size_t { 0 };
        auto terminal_status = std::optional<SearchStatus> {};
        auto finished_priority = std::optional<ygg::float_t> {};
        auto layer_statistics = std::optional<Statistics> {};
        auto next_active_priority = std::optional<ygg::float_t> {};
        auto release_workers = false;
        {
            auto lock = std::unique_lock(m_layer_mutex);
            if (!execution.running())
                return;

            generation = m_layer_generation.load(std::memory_order_relaxed);
            assert(static_cast<size_t>(static_cast<ygg::uint_t>(worker.index.value)) < engine.num_workers());
            m_waiting_workers.insert(worker.index);
            assert(m_waiting_workers.size() <= engine.num_workers());
            if (m_waiting_workers.size() == engine.num_workers())
            {
                m_waiting_workers.clear();
                auto next_priority = std::numeric_limits<ygg::float_t>::infinity();
                auto num_open_entries = size_t { 0 };
                for (size_t i = 0; i < engine.num_workers(); ++i)
                {
                    const auto& search = engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(i))).search;
                    next_priority = std::min(next_priority, search.min_priority());
                    num_open_entries += search.num_open_entries();
                }

                const auto work = execution.m_work.load(std::memory_order_acquire);
                const auto num_pending = execution.m_num_pending.load(std::memory_order_relaxed);
                if (work != num_open_entries + num_pending)
                    throw std::logic_error("Parallel search work credits are inconsistent with the open lists.");

                const auto incumbent = execution.incumbent_cost();
                // A delivery not yet received can open a state of this layer: nothing is decided until its owner accepts it.
                if (num_pending == 0 && incumbent != std::numeric_limits<ygg::float_t>::infinity() && next_priority >= incumbent)
                    terminal_status = SearchStatus::SOLVED;
                else if (num_pending == 0 && num_open_entries == 0)
                    terminal_status = SearchStatus::EXHAUSTED;
                else if (num_pending == 0)
                {
                    const auto active_priority = m_active_priority.load(std::memory_order_relaxed);
                    if (next_priority > active_priority)
                    {
                        finished_priority = active_priority;
                        next_active_priority = next_priority;
                        // Keep timed-out waiters from leaving and updating their statistics during the snapshot.
                        layer_statistics = engine.collect_priority_layer_statistics();
                    }
                    // A counted waiter received eligible work before sleeping. Resume the current layer without reporting it as finished.
                }

                release_workers = true;
            }
        }

        if (release_workers)
        {
            if (terminal_status)
            {
                execution.set_terminal(*terminal_status);
                execution.notify_if_stopped(engine);
            }
            else
            {
                if (layer_statistics)
                    engine.on_finish_priority_layer(*finished_priority, *layer_statistics);
                if (next_active_priority)
                    m_active_priority.store(*next_active_priority, std::memory_order_release);
                m_layer_generation.fetch_add(1, std::memory_order_release);
                execution.notify_workers(engine);
            }
            return;
        }

        auto lock = std::unique_lock(worker.execution.mutex);
        const auto ready = [&]
        {
            return !execution.running() || m_layer_generation.load(std::memory_order_acquire) != generation || can_expand(execution, worker)
                   || !worker.execution.pending.empty();
        };
        auto timed_out = false;
        if (execution.m_deadline)
            timed_out = !worker.execution.condition.wait_until(lock, *execution.m_deadline, ready) && execution.running();
        else
            worker.execution.condition.wait(lock, ready);

        lock.unlock();
        {
            const auto layer_lock = std::lock_guard(m_layer_mutex);
            m_waiting_workers.erase(worker.index);
        }
        if (timed_out)
        {
            execution.set_terminal(SearchStatus::OUT_OF_TIME);
            execution.notify_if_stopped(engine);
        }
    }

    // Justification: protects waiting-worker membership and makes advancing or terminating a synchronized priority layer one decision; it is never held
    // together with a worker mutex.
    std::mutex m_layer_mutex;
    std::atomic<ygg::float_t> m_active_priority { std::numeric_limits<ygg::float_t>::infinity() };
    std::atomic<size_t> m_layer_generation { 0 };
    /// The workers waiting for the active priority layer to finish.
    urd::Store<urd::set<urd::index<Worker>>, urd::dense> m_waiting_workers;
    bool m_synchronize_priority_layers { false };
};

template<TaskKind Kind, SearchPolicyConcept<Kind> SearchPolicy, StateRoutingPolicyConcept<Kind> StatePolicy>
    requires std::same_as<SearchTagT<SearchPolicy>, ParallelSearch>
class ParallelExecutionPolicy
{
    using BuilderPtr = StateBuilderHandle<Kind>;
    using CoordinationPolicy = ParallelLayerCoordinationPolicy<SearchPolicy>;
    using Metadata = SuccessorMetadataT<SearchPolicy>;

    template<typename, bool>
    friend class ParallelLayerCoordinationPolicy;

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
    };

    explicit ParallelExecutionPolicy(uint64_t seed) : m_state_policy(seed) {}

    template<typename Options>
    static void validate(const Options& options)
    {
        if (options.num_search_workers <= 1)
            throw std::invalid_argument("Parallel search requires num_search_workers to be greater than one.");
        if (options.num_search_workers > std::numeric_limits<ygg::uint_t>::max())
            throw std::invalid_argument("Parallel search worker count exceeds the worker index range.");
    }

    template<typename Options>
    static size_t num_workers(const Options& options) noexcept
    { return options.num_search_workers; }

    template<typename Options>
    static size_t search_node_divisor(const Options& options) noexcept
    { return StatePolicy::search_node_divisor(num_workers(options)); }

    static urd::index<State<Kind>> search_node_index(urd::index<State<Kind>> state, urd::index<Worker> worker, size_t num_workers) noexcept
    { return StatePolicy::search_node_index(state, worker, num_workers); }

    template<typename Engine>
    auto prepare_start_state(Engine& engine, const StateBuilderView<Kind>& start_state)
    { return m_state_policy.prepare_start_state(engine, start_state); }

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
        m_work.store(1, std::memory_order_relaxed);
        m_num_pending.store(0, std::memory_order_relaxed);
        m_num_states.store(1, std::memory_order_relaxed);
        m_collect_destination_lock_statistics = options.collect_destination_lock_statistics;
        m_coordination.start(start_priority, options, num_workers(options));
        m_deadline = deadline;
    }

    template<typename Engine>
    void invoke(Engine& engine)
    {
        auto threads = urd::Store<urd::sequence<std::jthread>> {};
        try
        {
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
        auto& received = worker.execution.received;
        {
            const auto lock = std::lock_guard(worker.execution.mutex);
            if (worker.execution.pending.empty())
                return false;
            std::swap(worker.execution.pending, received);
        }
        m_num_pending.fetch_sub(received.size(), std::memory_order_relaxed);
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
        static_cast<void>(consider_goal(WorkerStateIndex<Kind> { worker.index, state.pack().index() }, g_value, SearchPolicy::terminate_on_goal));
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

    bool reserve_state(ygg::uint_t max_num_states) noexcept
    {
        auto count = m_num_states.load(std::memory_order_relaxed);
        while (count < max_num_states)
        {
            if (m_num_states.compare_exchange_weak(count, count + 1, std::memory_order_relaxed))
                return true;
        }
        return false;
    }

    void retain_successor() noexcept { m_work.fetch_add(1, std::memory_order_relaxed); }

    template<typename Engine>
    void finish_expansion(Engine& engine)
    {
        const auto old = m_work.fetch_sub(1, std::memory_order_acq_rel);
        assert(old > 0);
        if (old != 1)
            return;

        {
            const auto lock = std::lock_guard(m_terminal_mutex);
            if (!running())
                return;
            m_status.store(m_goal ? SearchStatus::SOLVED : SearchStatus::EXHAUSTED, std::memory_order_release);
        }
        notify_workers(engine);
    }

private:
    template<typename Engine, typename WorkerData>
    void wait_for_open(Engine& engine, WorkerData& worker)
    {
        auto lock = std::unique_lock(worker.execution.mutex);
        const auto ready = [&] { return !running() || !worker.search.empty() || !worker.execution.pending.empty(); };
        if (m_deadline)
        {
            if (!worker.execution.condition.wait_until(lock, *m_deadline, ready) && running())
            {
                lock.unlock();
                set_terminal(SearchStatus::OUT_OF_TIME);
                notify_if_stopped(engine);
            }
        }
        else
        {
            worker.execution.condition.wait(lock, ready);
        }
    }

public:
    template<typename Engine>
    void notify_if_stopped(Engine& engine)
    {
        if (!running())
            notify_workers(engine);
    }

private:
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
    std::atomic<ygg::uint_t> m_num_states { 0 };
    std::atomic<ygg::float_t> m_best_h_value { std::numeric_limits<ygg::float_t>::infinity() };
    std::atomic<ygg::float_t> m_incumbent_cost { std::numeric_limits<ygg::float_t>::infinity() };
    bool m_collect_destination_lock_statistics { false };
    std::optional<WorkerStateIndex<Kind>> m_goal;
    std::exception_ptr m_exception;
};

template<TaskKind Kind, SearchPolicyConcept<Kind> SearchPolicy, ExecutionPolicyConcept<Kind, SearchPolicy> ExecutionPolicy, typename WorkerData>
class WorkerPolicy<ParallelSearch, Kind, SearchPolicy, ExecutionPolicy, WorkerData>
{
public:
    WorkerPolicy(const Environment<DeterministicTag, Kind>& environment,
                 Heuristic<Kind>& heuristic,
                 const OptionsT<SearchPolicy>& options,
                 const EventHandlerPtrT<SearchPolicy>& event_handler) :
        m_caller_state_repository(environment.state_repository().get())
    {
        auto& state_repository = *environment.state_repository();
        auto& axiom_evaluator = *environment.axiom_evaluator();
        auto& successor_generator = *environment.successor_generator();
        const auto num_workers = ExecutionPolicy::num_workers(options);
        constexpr auto uses_owner_repositories = ExecutionPolicy::uses_owner_repositories;
        if constexpr (uses_owner_repositories)
        {
            m_owner_state_repositories.reserve(num_workers);
            for (size_t i = 0; i < num_workers; ++i)
                m_owner_state_repositories.push_back(StateRepository<Kind>::create(state_repository.task()));
        }

        m_workers.reserve(num_workers);

        auto pruning_strategy = options.pruning_strategy ? options.pruning_strategy : PruningStrategy<Kind>::create();
        auto goal_strategy = options.goal_strategy ? options.goal_strategy : ConjunctiveGoalStrategy<Kind>::create(environment.axiom_evaluator());
        auto root_state_repository = uses_owner_repositories ? m_owner_state_repositories.front() : environment.state_repository();
        m_workers.push_back(std::make_unique<WorkerData>(urd::index<Worker>(0),
                                                         std::move(root_state_repository),
                                                         environment.axiom_evaluator(),
                                                         environment.successor_generator(),
                                                         borrowed(heuristic),
                                                         num_workers,
                                                         options,
                                                         pruning_strategy,
                                                         goal_strategy,
                                                         make_worker_event_handler(event_handler, urd::index<Worker>(0))));

        for (size_t i = 1; i < num_workers; ++i)
        {
            const auto index = urd::index<Worker>(static_cast<ygg::uint_t>(i));
            auto worker_state_repository = uses_owner_repositories ? m_owner_state_repositories[i] : state_repository.make_worker(StorageSharing::SHARED);
            auto worker_axiom_evaluator = axiom_evaluator.make_worker();
            auto worker_successor_generator = successor_generator.make_worker();
            auto worker_heuristic = heuristic.make_worker();
            if (!worker_state_repository)
                throw std::invalid_argument("Parallel search state repository does not support worker construction.");
            if (!worker_axiom_evaluator)
                throw std::invalid_argument("Parallel search axiom evaluator does not support worker construction.");
            if (!worker_successor_generator)
                throw std::invalid_argument("Parallel search successor generator does not support worker construction.");
            if (!worker_heuristic)
                throw std::invalid_argument("Parallel search heuristic does not support worker construction.");
            auto worker_pruning_strategy = pruning_strategy->make_worker(index);
            if (!worker_pruning_strategy)
                throw std::invalid_argument("Parallel search pruning strategy does not support worker construction.");
            auto worker_goal_strategy = goal_strategy->make_worker(index);
            if (!worker_goal_strategy)
                throw std::invalid_argument("Parallel search goal strategy does not support worker construction.");
            auto worker_event_handler = make_worker_event_handler(event_handler, index);
            m_workers.push_back(std::make_unique<WorkerData>(index,
                                                             std::move(worker_state_repository),
                                                             std::move(worker_axiom_evaluator),
                                                             std::move(worker_successor_generator),
                                                             std::move(worker_heuristic),
                                                             num_workers,
                                                             options,
                                                             std::move(worker_pruning_strategy),
                                                             std::move(worker_goal_strategy),
                                                             std::move(worker_event_handler)));
        }

        if constexpr (uses_owner_repositories)
        {
            // Storage is concurrent, but every sender needs private backend scratch for each owner.
            for (size_t sender = 0; sender < num_workers; ++sender)
            {
                auto& registration_repositories = m_workers[sender]->registration_repositories;
                registration_repositories.reserve(num_workers);
                for (size_t owner = 0; owner < num_workers; ++owner)
                {
                    auto repository =
                        sender == owner ? m_owner_state_repositories[owner] : m_owner_state_repositories[owner]->make_worker(StorageSharing::SHARED);
                    if (!repository)
                        throw std::invalid_argument("Parallel search state repository does not support worker construction.");
                    registration_repositories.push_back(std::move(repository));
                }
            }
        }
    }

    [[nodiscard]] size_t size() const noexcept { return m_workers.size(); }

    WorkerData& get(urd::index<Worker> index) noexcept
    {
        const auto value = static_cast<size_t>(static_cast<ygg::uint_t>(index.value));
        assert(value < m_workers.size());
        return *m_workers[value];
    }

    template<typename Callback>
    void for_each(Callback callback)
    {
        for (auto& worker : m_workers)
            callback(*worker);
    }

    std::pair<OwnedPlanBuilderView<DeterministicTag, Kind>, OwnedNodeBuilderView<Kind>> reconstruct_solution(WorkerStateIndex<Kind> goal,
                                                                                                             const OptionsT<SearchPolicy>& options)
    {
        auto views = urd::Store<urd::sequence<WorkerSearchSpaceView<Kind, SearchNodeT<SearchPolicy>>>> {};
        views.reserve(size());
        const auto state_index_divisor = ExecutionPolicy::search_node_divisor(options);
        for_each(
            [&](auto& worker)
            {
                views.push_back(WorkerSearchSpaceView<Kind, SearchNodeT<SearchPolicy>> {
                    worker.environment,
                    worker.search.search_nodes(),
                    state_index_divisor,
                });
            });

        auto plan =
            PlanReconstructionPolicy<ParallelSearch>::extract_total_ordered_plan(goal,
                                                                                 std::span<const WorkerSearchSpaceView<Kind, SearchNodeT<SearchPolicy>>>(views),
                                                                                 *m_caller_state_repository,
                                                                                 options.cost_mode);
        auto owned = OwnedPlanBuilderView<DeterministicTag, Kind>(std::move(plan), m_caller_state_repository);
        auto goal_node = OwnedNodeBuilderView<Kind>(keyed_node<Kind>(owned.goal_node()), m_caller_state_repository);
        return { std::move(owned), std::move(goal_node) };
    }

private:
    StateRepository<Kind>* m_caller_state_repository;
    urd::Store<urd::sequence<StateRepositoryPtr<Kind>>> m_owner_state_repositories;
    urd::Store<urd::sequence<std::unique_ptr<WorkerData>>> m_workers;
};

/// Runs search policy Policy (A*, GBFS, BrFS) sequentially or, with more than one worker, in parallel; name prefixes
/// errors. A temporal plan gets its schedule.
template<template<TaskKind, SearchKind> class Policy, TaskKind Kind>
SearchResult<Kind> find_solution(Environment<DeterministicTag, Kind>& environment,
                                 Heuristic<Kind>& heuristic,
                                 const OptionsT<Policy<Kind, SequentialSearch>>& options,
                                 std::string_view name)
{
    if (options.num_search_workers == 0)
        throw std::invalid_argument(std::string(name) + "::find_solution(...): num_search_workers must be greater than zero.");
    if constexpr (Policy<Kind, SequentialSearch>::orders_by_metric)
        require_search_metric(*environment.successor_generator()->task(), name);

    if (options.num_search_workers == 1)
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
        case DistHashMode::LMCUT:
            return run.template operator()<HashDistributedStatePolicy<Kind, LMCutDistHashTag>>();
    }
    throw std::invalid_argument(std::string(name) + "::find_solution(...): unknown distribution hash mode.");
}

}

#endif
