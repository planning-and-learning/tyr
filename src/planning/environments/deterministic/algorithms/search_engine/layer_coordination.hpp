// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_LAYER_COORDINATION_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_LAYER_COORDINATION_HPP_

#include "distributed.hpp"
#include "engine.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <condition_variable>
#include <cstddef>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>

/// When the workers of a parallel search wait, and how those of one ordered by priority layers go from one to the next.
namespace tyr::planning::detail
{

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
    {
        if (!execution.wait(engine, worker, [&] { return !worker.search.empty(); }))
            execution.stop(engine, SearchStatus::OUT_OF_TIME);
    }

    template<typename ExecutionPolicy>
    static std::optional<ProcessIdle> idle(const ExecutionPolicy& execution) noexcept
    {
        if (execution.work() != 0)
            return std::nullopt;
        return ProcessIdle { std::numeric_limits<ygg::float_t>::infinity(), 0 };
    }

    template<typename Engine>
    [[noreturn]] static void advance(Engine&, ygg::float_t)
    { throw std::logic_error("A search without priority layers advances none."); }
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
        m_idle.reset();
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
            ParallelLayerCoordinationPolicy<SearchPolicy, false>::wait_for_work(execution, engine, worker);
    }

    /// Whether this process has nothing to do in the active layer (all its workers wait, none can expand, nothing to
    /// accept), as its last waiting worker found.
    template<typename ExecutionPolicy>
    std::optional<ProcessIdle> idle(const ExecutionPolicy& execution)
    {
        if (!m_synchronize_priority_layers)
            return ParallelLayerCoordinationPolicy<SearchPolicy, false>::idle(execution);
        const auto lock = std::lock_guard(m_layer_mutex);
        return m_idle;
    }

    /// Every process found its layer finished: the next one starts.
    template<typename Engine>
    void advance(Engine& engine, ygg::float_t next_priority)
    {
        engine.on_finish_priority_layer(m_active_priority.load(std::memory_order_acquire));
        {
            // What this process found holds for the finished layer only.
            const auto lock = std::lock_guard(m_layer_mutex);
            m_idle.reset();
        }
        m_active_priority.store(next_priority, std::memory_order_release);
        m_layer_generation.fetch_add(1, std::memory_order_release);
    }

private:
    struct FinishedLayer
    {
        ygg::float_t priority { 0 };
        ygg::float_t next_priority { 0 };
        std::optional<Statistics> statistics;  ///< If the options collect them.
    };

    /// What the last worker to wait decides: the search ends, the layer is finished, or (neither) it goes on.
    struct Verdict
    {
        std::optional<SearchStatus> terminal_status;
        std::optional<FinishedLayer> finished_layer;
    };

    template<typename ExecutionPolicy, typename Engine, typename WorkerData>
    void wait_for_priority_layer(ExecutionPolicy& execution, Engine& engine, WorkerData& worker)
    {
        auto generation = size_t { 0 };
        auto verdict = std::optional<Verdict> {};
        {
            const auto lock = std::lock_guard(m_layer_mutex);
            if (!execution.running())
                return;

            generation = m_layer_generation.load(std::memory_order_relaxed);
            assert(static_cast<size_t>(static_cast<ygg::uint_t>(worker.index.value)) < engine.num_workers());
            m_waiting_workers.insert(worker.index);
            assert(m_waiting_workers.size() <= engine.num_workers());
            if (m_waiting_workers.size() == engine.num_workers())
                verdict = decide(execution, engine);
        }

        if (verdict)
            enact(execution, engine, *verdict);
        else
            sleep(execution, engine, worker, generation);
    }

    /// With every worker waiting (under `m_layer_mutex`): the verdict, or none if the processes of a distributed search
    /// decide together (Distribution::poll), this process being idle.
    template<typename ExecutionPolicy, typename Engine>
    std::optional<Verdict> decide(ExecutionPolicy& execution, Engine& engine)
    {
        auto next_priority = std::numeric_limits<ygg::float_t>::infinity();
        auto num_open_entries = size_t { 0 };
        for (size_t i = 0; i < engine.num_workers(); ++i)
        {
            const auto& search = engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(i))).search;
            next_priority = std::min(next_priority, search.min_priority());
            num_open_entries += search.num_open_entries();
        }

        // Another process's deliveries can arrive between the two reads: only without them must the counts agree.
        const auto work = execution.work();
        const auto num_pending = execution.num_pending();
        if (!execution.distributed() && work != num_open_entries + num_pending)
            throw std::logic_error("Parallel search work credits are inconsistent with the open lists.");

        const auto active_priority = m_active_priority.load(std::memory_order_relaxed);
        const auto incumbent = execution.incumbent_cost();
        const auto has_incumbent = incumbent != std::numeric_limits<ygg::float_t>::infinity();
        const auto beats_incumbent = !has_incumbent || next_priority < incumbent;
        const auto layer_continues = num_open_entries > 0 && next_priority <= active_priority && beats_incumbent;

        if (execution.distributed() && num_pending == 0 && !layer_continues)
        {
            m_idle = ProcessIdle { next_priority, num_open_entries };
            return std::nullopt;
        }

        m_waiting_workers.clear();
        // A delivery not yet received can open a state of this layer: nothing is decided until its owner accepts it. A
        // counted waiter can also have received eligible work before sleeping.
        if (num_pending != 0 || layer_continues)
            return Verdict {};
        if (!beats_incumbent)
            return Verdict { SearchStatus::SOLVED, std::nullopt };
        if (num_open_entries == 0)
            return Verdict { SearchStatus::EXHAUSTED, std::nullopt };
        // Under the lock, timed-out waiters cannot leave and update their statistics during the snapshot.
        return Verdict { std::nullopt, FinishedLayer { active_priority, next_priority, engine.collect_priority_layer_statistics() } };
    }

    template<typename ExecutionPolicy, typename Engine>
    void enact(ExecutionPolicy& execution, Engine& engine, const Verdict& verdict)
    {
        if (verdict.terminal_status)
        {
            execution.stop(engine, *verdict.terminal_status);
            return;
        }
        if (verdict.finished_layer)
        {
            if (verdict.finished_layer->statistics)
                engine.on_finish_priority_layer(verdict.finished_layer->priority, *verdict.finished_layer->statistics);
            m_active_priority.store(verdict.finished_layer->next_priority, std::memory_order_release);
        }
        m_layer_generation.fetch_add(1, std::memory_order_release);
        execution.notify_workers(engine);
    }

    /// Until the layer after `generation` starts, the worker has something to do, or the search stops.
    template<typename ExecutionPolicy, typename Engine, typename WorkerData>
    void sleep(ExecutionPolicy& execution, Engine& engine, WorkerData& worker, size_t generation)
    {
        const auto in_time =
            execution.wait(engine, worker, [&] { return m_layer_generation.load(std::memory_order_acquire) != generation || can_expand(execution, worker); });
        {
            const auto lock = std::lock_guard(m_layer_mutex);
            m_waiting_workers.erase(worker.index);
            m_idle.reset();
        }
        if (!in_time)
            execution.stop(engine, SearchStatus::OUT_OF_TIME);
    }

    // Justification: protects waiting-worker membership and makes advancing or terminating a synchronized priority layer one decision; it is never held
    // together with a worker mutex.
    std::mutex m_layer_mutex;
    std::atomic<ygg::float_t> m_active_priority { std::numeric_limits<ygg::float_t>::infinity() };
    std::atomic<size_t> m_layer_generation { 0 };
    /// The workers waiting for the active priority layer to finish.
    urd::Store<urd::set<urd::index<Worker>>, urd::dense> m_waiting_workers;
    /// Set while this process of a distributed search is idle (under `m_layer_mutex`).
    std::optional<ProcessIdle> m_idle;
    bool m_synchronize_priority_layers { false };
};

}

#endif
