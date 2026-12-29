// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_STATE_OWNERSHIP_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_STATE_OWNERSHIP_HPP_

#include "engine.hpp"
#include "state_messages.hpp"
#include "tyr/planning/environments/deterministic/algorithms/state_routing/dist_hash.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

/// Which worker of a parallel search owns a state, and where it is stored.
namespace tyr::planning::detail
{

/// A successor's state with the worker owning it.
template<TaskKind Kind>
struct PreparedTarget
{
    urd::index<Worker> owner;
    UnextendedNodeBuilder<Kind> node;
    /// The process owning the state, if not this one (`owner` is then its worker there); the state is not registered.
    std::optional<size_t> remote_rank;
};

template<TaskKind Kind, typename HashKind>
class HashDistributedStatePolicy
{
    using BuilderPtr = UnextendedStateBuilderHandle<Kind>;

public:
    static constexpr bool uses_owner_repositories = true;

    using PreparedTarget = detail::PreparedTarget<Kind>;

    explicit HashDistributedStatePolicy(uint64_t seed) : m_dist_hash(seed), m_seed(seed) {}

    /// The workers of all processes, numbered process by process; this process's are those from `first_worker`.
    void distribute(size_t num_global_workers, size_t first_worker) noexcept
    {
        m_num_global_workers = num_global_workers;
        m_first_worker = first_worker;
    }

    [[nodiscard]] bool owns_start() const noexcept { return m_owns_start; }

    template<typename Engine>
    std::pair<urd::index<Worker>, UnextendedStateBuilderHandle<Kind>> prepare_start_state(Engine& engine, const UnextendedStateBuilderView<Kind>& start_state)
    {
        m_dist_hash.initialize(start_state);
        const auto global = global_owner(start_state, num_global_workers(engine));
        m_owns_start = global >= m_first_worker && global < m_first_worker + engine.num_workers();
        // Another process owns it: this one registers it only to evaluate it.
        const auto owner = urd::index<Worker>(static_cast<ygg::uint_t>(m_owns_start ? global - m_first_worker : 0));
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
        const auto global = global_owner(urd::resolve(*target, *sender.state_repository), num_global_workers(engine));
        if (global < m_first_worker || global >= m_first_worker + num_workers)
            return PreparedTarget {
                urd::index<Worker>(static_cast<ygg::uint_t>(global % num_workers)),
                UnextendedNodeBuilder<Kind> { .state = std::move(target),
                                              .metric = metric,
                                              .total_cost = accumulators.total_cost,
                                              .total_time = accumulators.total_time },
                global / num_workers,
            };
        const auto owner = urd::index<Worker>(static_cast<ygg::uint_t>(global - m_first_worker));
        const auto owner_index = static_cast<size_t>(owner.value);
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
            UnextendedNodeBuilder<Kind> { .state = std::move(target),
                                          .metric = metric,
                                          .total_cost = accumulators.total_cost,
                                          .total_time = accumulators.total_time },
            std::nullopt,
        };
    }

    static size_t search_node_divisor(size_t) noexcept { return 1; }

    static urd::index<UnextendedState<Kind>> search_node_index(urd::index<UnextendedState<Kind>> state, urd::index<Worker>, size_t) noexcept { return state; }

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
    template<typename Engine>
    size_t num_global_workers(const Engine& engine) const noexcept
    { return m_num_global_workers == 0 ? engine.num_workers() : m_num_global_workers; }

    /// The worker owning `state` among the workers of all processes. Processes number a lifted task's atoms apart: a
    /// distributed lifted search hashes its atoms' predicates and objects.
    template<typename V>
    size_t global_owner(const V& state, size_t num_global_workers) const
    {
        if constexpr (std::same_as<Kind, LiftedTag>)
            if (m_num_global_workers != 0)
                return static_cast<size_t>(lifted_state_hash(state, m_seed) % num_global_workers);
        return static_cast<size_t>(m_dist_hash.owner(state, num_global_workers).value);
    }

    DistHash<Kind, HashKind> m_dist_hash;
    uint64_t m_seed;
    size_t m_num_global_workers { 0 };
    size_t m_first_worker { 0 };
    bool m_owns_start { true };
};

template<TaskKind Kind>
class SharedStatePolicy
{
    using BuilderPtr = UnextendedStateBuilderHandle<Kind>;

public:
    static constexpr bool uses_owner_repositories = false;

    using PreparedTarget = detail::PreparedTarget<Kind>;

    explicit SharedStatePolicy(uint64_t) noexcept {}

    static void distribute(size_t, size_t) noexcept {}

    static constexpr bool owns_start() noexcept { return true; }

    template<typename Engine>
    static std::pair<urd::index<Worker>, UnextendedStateBuilderHandle<Kind>> prepare_start_state(Engine& engine,
                                                                                                 const UnextendedStateBuilderView<Kind>& start_state)
    {
        const auto start_owner = SharedStatePolicy::owner(start_state.pack().index(), engine.num_workers());
        return { start_owner, start_state.context().registered_state(start_state.pack().index()) };
    }

    static urd::index<Worker> owner(urd::index<UnextendedState<Kind>> state, size_t num_workers) noexcept
    {
        assert(num_workers > 0);
        return urd::index<Worker>(static_cast<ygg::uint_t>(state.value % num_workers));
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
            UnextendedNodeBuilder<Kind> { .state = std::move(target),
                                          .metric = metric,
                                          .total_cost = accumulators.total_cost,
                                          .total_time = accumulators.total_time },
            std::nullopt,
        };
    }

    static size_t search_node_divisor(size_t num_workers) noexcept { return num_workers; }

    static urd::index<UnextendedState<Kind>>
    search_node_index(urd::index<UnextendedState<Kind>> state, [[maybe_unused]] urd::index<Worker> worker, size_t num_workers) noexcept
    {
        assert(owner(state, num_workers) == worker);
        return urd::index<UnextendedState<Kind>>(static_cast<ygg::uint_t>(state.value / num_workers));
    }

    static uint64_t owned_state_count(uint64_t num_states, urd::index<Worker> worker, size_t num_workers) noexcept
    {
        const auto worker_index = static_cast<uint64_t>(worker.value);
        const auto worker_count = static_cast<uint64_t>(num_workers);
        return num_states <= worker_index ? uint64_t { 0 } : 1 + (num_states - 1 - worker_index) / worker_count;
    }

    template<typename Engine>
    static void snapshot_worker_state_statistics(Engine& engine)
    {
        const auto& repository = *engine.worker(urd::index<Worker>(0)).state_repository;
        const auto num_states = repository.template size<UnextendedState<Kind>>();
        const auto memory_usage = repository.memory_usage();
        for (size_t i = 0; i < engine.num_workers(); ++i)
        {
            auto& worker = engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(i)));
            worker.statistics.set_num_registered_states(owned_state_count(num_states, worker.index, engine.num_workers()));
            worker.statistics.set_state_storage_memory_usage(i == 0 ? memory_usage : 0);
        }
    }
};

}

#endif
