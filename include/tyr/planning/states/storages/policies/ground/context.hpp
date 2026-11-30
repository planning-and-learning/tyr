// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_GROUND_CONTEXT_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_GROUND_CONTEXT_HPP_

// The storage context of ground states under the vector policies (TreeVector, Hashset) and the sets its storages lie in
// (StorageSet): included before the pools, so that a storage's key reads its handle from the set (state_storage.hpp).
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/ground/state_layout.hpp"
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

/// Fluent facts and derived atoms packed bitwise into blocks, each interned whole; numeric values in a pool with `Tags`.
template<typename... Tags, bool ThreadSafe>
struct StateStorageContext<GroundTag, Vectors<Tags...>, ThreadSafe>
{
    using ArraySet =
        urd::Store<urd::pool<urd::Store<urd::sequence<ygg::uint_t>, urd::frozen>>, std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;
    using FloatVectorSet = urd::
        Store<urd::pool<urd::Store<urd::sequence<ygg::float_t>, urd::frozen>>, Tags..., std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;

    /// Temporal parts, packed into words, stored whole (temporal.hpp).
    using TemporalSet =
        urd::Store<urd::pool<urd::Store<urd::sequence<std::uint64_t>, urd::frozen>>, std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;

    explicit StateStorageContext(const Task<GroundTag>& task) : layout(task) {}

    StateLayout<GroundTag> layout;
    ArraySet fluent_array_set;
    ArraySet derived_array_set;
    FloatVectorSet float_vectors;
    TemporalSet temporals;
    /// Monitors (PDDL 3), packed into words likewise (monitor.hpp).
    using MonitorSet = TemporalSet;
    MonitorSet monitors;

    [[nodiscard]] size_t memory_usage() const noexcept
    {
        return urd::memory_usage(fluent_array_set) + urd::memory_usage(derived_array_set) + urd::memory_usage(float_vectors) + urd::memory_usage(temporals)
               + urd::memory_usage(monitors);
    }
};

/// Fluent facts and derived atoms are stored packed, each in an ArraySet of its own.
template<typename... Tags, bool ThreadSafe>
struct StorageSet<FactStorage<GroundTag>, StateStorageContext<GroundTag, Vectors<Tags...>, ThreadSafe>>
{
    using type = typename StateStorageContext<GroundTag, Vectors<Tags...>, ThreadSafe>::ArraySet;
};

template<typename... Tags, bool ThreadSafe>
struct StorageSet<AtomStorage<GroundTag>, StateStorageContext<GroundTag, Vectors<Tags...>, ThreadSafe>>
{
    using type = typename StateStorageContext<GroundTag, Vectors<Tags...>, ThreadSafe>::ArraySet;
};

}

#endif
