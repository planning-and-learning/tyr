// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_TREE_BITSET_CONTEXT_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_TREE_BITSET_CONTEXT_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/ground/state_layout.hpp"
#include "tyr/planning/states/storages/policies/tags.hpp"
#include "tyr/planning/states/storages/policies/tree_bitset/block.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <type_traits>
#include <urd/memory.hpp>
#include <urd/repr/pools/tree_bitset.hpp>
#include <urd/repr/pools/tree_vector.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

template<TaskKind Kind, bool ThreadSafe>
struct StateStorageContext<Kind, TreeBitset, ThreadSafe>
{
    using FloatVectorSet = urd::Store<urd::pool<urd::Store<urd::sequence<ygg::float_t>, urd::frozen>>,
                                      urd::structural_sharing,
                                      std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;
    /// Rows are the unpacked StateBits themselves, so that they go in and are read back by their words.
    using BitsetSet = urd::Store<urd::pool<StateBits>, urd::structural_sharing, std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;

    /// Temporal parts, packed into words, stored whole (temporal.hpp).
    using TemporalSet =
        urd::Store<urd::pool<urd::Store<urd::sequence<std::uint64_t>, urd::frozen>>, std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;

    explicit StateStorageContext(const Task<Kind>& task) : layout(task) {}

    StateLayout<Kind> layout;
    FloatVectorSet float_vectors;
    BitsetSet bitsets;
    TemporalSet temporals;
    /// Monitors (PDDL 3), packed into words likewise (monitor.hpp).
    using MonitorSet = TemporalSet;
    MonitorSet monitors;

    [[nodiscard]] size_t memory_usage() const noexcept
    { return urd::memory_usage(float_vectors) + urd::memory_usage(bitsets) + urd::memory_usage(temporals) + urd::memory_usage(monitors); }
};

/// Fluent facts and derived atoms are stored in the bitset trees.
template<TaskKind Kind, bool ThreadSafe>
struct StorageSet<FactStorage<Kind>, StateStorageContext<Kind, TreeBitset, ThreadSafe>>
{
    using type = typename StateStorageContext<Kind, TreeBitset, ThreadSafe>::BitsetSet;
};

template<TaskKind Kind, bool ThreadSafe>
struct StorageSet<AtomStorage<Kind>, StateStorageContext<Kind, TreeBitset, ThreadSafe>>
{
    using type = typename StateStorageContext<Kind, TreeBitset, ThreadSafe>::BitsetSet;
};

}

#endif
