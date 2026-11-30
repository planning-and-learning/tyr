// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_LIFTED_CONTEXT_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_LIFTED_CONTEXT_HPP_

// The storage context of lifted states under the vector policies (TreeVector, Hashset) and the sets its storages lie in
// (StorageSet): included before the pools, so that a storage's key reads its handle from the set (state_storage.hpp).
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/policies/tags.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <cstdint>
#include <type_traits>
#include <urd/memory.hpp>
#include <urd/repr/pools/pools.hpp>
#include <urd/repr/pools/tree_vector.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// Fluent facts and derived atoms as the vectors of their true positions, numeric values as vectors; both in pools with `Tags`.
template<typename... Tags, bool ThreadSafe>
struct StateStorageContext<LiftedTag, Vectors<Tags...>, ThreadSafe>
{
    using UintVectorSet = urd::
        Store<urd::pool<urd::Store<urd::sequence<ygg::uint_t>, urd::frozen>>, Tags..., std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;
    using FloatVectorSet = urd::
        Store<urd::pool<urd::Store<urd::sequence<ygg::float_t>, urd::frozen>>, Tags..., std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;

    /// Temporal parts, packed into words, stored whole (temporal.hpp).
    using TemporalSet =
        urd::Store<urd::pool<urd::Store<urd::sequence<std::uint64_t>, urd::frozen>>, std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;

    explicit StateStorageContext(const Task<LiftedTag>&) noexcept {}

    UintVectorSet uint_vectors;
    FloatVectorSet float_vectors;
    TemporalSet temporals;
    /// Monitors (PDDL 3), packed into words likewise (monitor.hpp).
    using MonitorSet = TemporalSet;
    MonitorSet monitors;

    [[nodiscard]] size_t memory_usage() const noexcept
    { return urd::memory_usage(uint_vectors) + urd::memory_usage(float_vectors) + urd::memory_usage(temporals) + urd::memory_usage(monitors); }
};

/// Fluent facts and derived atoms are stored as their true positions in the UintVectorSet.
template<typename... Tags, bool ThreadSafe>
struct StorageSet<FactStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Tags...>, ThreadSafe>>
{
    using type = typename StateStorageContext<LiftedTag, Vectors<Tags...>, ThreadSafe>::UintVectorSet;
};

template<typename... Tags, bool ThreadSafe>
struct StorageSet<AtomStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Tags...>, ThreadSafe>>
{
    using type = typename StateStorageContext<LiftedTag, Vectors<Tags...>, ThreadSafe>::UintVectorSet;
};

}

#endif
