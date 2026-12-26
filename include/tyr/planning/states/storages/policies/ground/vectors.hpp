// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_GROUND_VECTORS_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_GROUND_VECTORS_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/storages/ground/state_layout.hpp"
#include "tyr/planning/states/storages/policies/ground/context.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/storages/policies/scratch.hpp"
#include "tyr/planning/states/storages/policies/tags.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <cstddef>
#include <span>
#include <type_traits>
#include <urd/memory.hpp>
#include <urd/repr/pools/pools.hpp>
#include <urd/repr/pools/tree.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

template<typename... Tags, bool ThreadSafe>
class StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>
{
public:
    using Context = StateStorageContext<GroundTag, Vectors<Dense, Tags...>, ThreadSafe>;
    using Unpacked = urd::builder<FactStorage<GroundTag>, StateRepository<GroundTag>>;
    using Handle = typename Context::ArraySet::handle_type;
    using Key = urd::key<FactStorage<GroundTag>>;

    StateComponentRepository(Context& ctx, StorageScratch& scratch);

    /// The store of a state repository's fluent fact storages (urd's InsertsRecordsOf, FindsRecordsOf,
    /// HandsOutRecordsOf, ContainsKeysOf): a record packed bitwise, stored once under its handle.
    template<typename Make>
    std::pair<Key, bool> insert(const urd::data<FactStorage<GroundTag>>& record, Make&& /*make*/)
    { return store(record); }

    [[nodiscard]] Key find(const urd::data<FactStorage<GroundTag>>& record) const;

    [[nodiscard]] StoredStorage<FactStorage<GroundTag>, StateComponentRepository> operator[](Key key) const noexcept { return { *this, key }; }

    /// Every handle of its kind names a storage of this pool: the state repository's workers share one pool, not layered.
    [[nodiscard]] bool contains(Key /*key*/) const noexcept { return true; }

    /// A stored storage's values, in their built form (StoredStorage's fields).
    [[nodiscard]] urd::Sequence<ygg::uint_t> unpack(Key key) const;

    /// The storages in its pool: its set's rows, none below it (not layered: urd::count_at's size and base).
    [[nodiscard]] std::size_t size() const noexcept { return m_array_set->size(); }

    [[nodiscard]] std::size_t base() const noexcept { return 0; }

    /// None of its own (urd::memory_usage): its set is its state repository's, its buffers its worker's.
    static constexpr auto memory_members() noexcept { return urd::Members<> {}; }

    /// Interns a builder (urd's insert_built): its key, and whether it was stored now.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked);

    /// Interns a successor's builder as the exact changes to its parent's (the hint), as flips of their bits. A
    /// pool with structural sharing rebuilds only the tree paths to them.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked, const SuccessorHint<GroundTag>& hint);

    /// The key of a builder's facts, where they are stored; else none: nothing is stored (urd's find_built).
    [[nodiscard]] Key find_built(const Unpacked& unpacked) const;

    /// Likewise, the facts looked up as the flips of its parent's (the hint), as insert_built would
    /// store them.
    [[nodiscard]] Key find_built(const Unpacked& unpacked, const SuccessorHint<GroundTag>& hint) const;

    void unpack(const Handle& packed, Unpacked& unpacked) const;

    /// Reads its stored storage of a key into a builder (urd's unpack_built).
    void unpack_built(Key key, Unpacked& unpacked) const { unpack(key.value, unpacked); }

private:
    /// A record stored: its values packed bitwise (insert's step, beside the record's definition).
    std::pair<Key, bool> store(const urd::data<FactStorage<GroundTag>>& record);
    /// The values, packed bitwise into `blocks` (the task's layout).
    void pack(std::span<const ygg::uint_t> values, urd::Sequence<ygg::uint_t>& blocks) const;
    /// A stored storage's values, read into `values` (its blocks into `blocks`, where the pool holds no row whole).
    void read(const Handle& packed, urd::Sequence<ygg::uint_t>& values, urd::Sequence<ygg::uint_t>& blocks) const;
    /// The flips of a successor's changes to its parent's blocks (the hint), into the scratch's flips, and the blocks of
    /// the row the pool stores: what insert_built and find_built with a hint share.
    std::size_t flips_to_parent(const Unpacked& unpacked, const SuccessorHint<GroundTag>& hint) const;

    typename Context::ArraySet* m_array_set;
    const StateLayout<GroundTag>* m_layout;
    StorageScratch* m_scratch;
};

template<typename... Tags, bool ThreadSafe>
class StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>
{
public:
    using Context = StateStorageContext<GroundTag, Vectors<Dense, Tags...>, ThreadSafe>;
    using Unpacked = urd::builder<AtomStorage<GroundTag>, StateRepository<GroundTag>>;
    using Handle = typename Context::ArraySet::handle_type;
    using Key = urd::key<AtomStorage<GroundTag>>;

    StateComponentRepository(Context& ctx, StorageScratch& scratch);

    /// The store of a state repository's derived atom storages (as the fluent facts'): a record's words in blocks,
    /// stored once under its handle.
    template<typename Make>
    std::pair<Key, bool> insert(const urd::data<AtomStorage<GroundTag>>& record, Make&& /*make*/)
    { return store(record); }

    [[nodiscard]] Key find(const urd::data<AtomStorage<GroundTag>>& record) const;

    [[nodiscard]] StoredStorage<AtomStorage<GroundTag>, StateComponentRepository> operator[](Key key) const noexcept { return { *this, key }; }

    /// Every handle of its kind names a storage of this pool: the state repository's workers share one pool, not layered.
    [[nodiscard]] bool contains(Key /*key*/) const noexcept { return true; }

    /// A stored storage's bits, in their built form.
    [[nodiscard]] StateBits unpack(Key key) const;

    /// The storages in its pool: its set's rows, none below it (not layered: urd::count_at's size and base).
    [[nodiscard]] std::size_t size() const noexcept { return m_array_set->size(); }

    [[nodiscard]] std::size_t base() const noexcept { return 0; }

    /// None of its own (urd::memory_usage): its set is its state repository's, its buffers its worker's.
    static constexpr auto memory_members() noexcept { return urd::Members<> {}; }

    /// Interns a builder (urd's insert_built): its key, and whether it was stored now.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked);

    /// Interns a successor's builder as the flips that turn its parent's derived atoms (the hint) into it.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked, const SuccessorHint<GroundTag>& hint);

    /// The key of a builder's derived atoms, where they are stored; else none: nothing is stored (urd's find_built).
    [[nodiscard]] Key find_built(const Unpacked& unpacked) const;

    /// Likewise, the atoms looked up as the flips that turn its parent's (the hint) into them, as insert_built would
    /// store them.
    [[nodiscard]] Key find_built(const Unpacked& unpacked, const SuccessorHint<GroundTag>& hint) const;

    void unpack(const Handle& packed, Unpacked& unpacked) const;

    /// Reads its stored storage of a key into a builder (urd's unpack_built).
    void unpack_built(Key key, Unpacked& unpacked) const { unpack(key.value, unpacked); }

private:
    /// A record stored: its words as blocks (insert's step, beside the record's definition).
    std::pair<Key, bool> store(const urd::data<AtomStorage<GroundTag>>& record);
    /// The bits' words, as blocks.
    void pack(std::span<const urd::word_t> words, urd::Sequence<ygg::uint_t>& blocks) const;
    /// A stored storage's bits, read into `bits` (its blocks into `blocks`, where the pool holds no row whole).
    void read(const Handle& packed, StateBits& bits, urd::Sequence<ygg::uint_t>& blocks) const;
    /// The flips that turn its parent's atoms (the hint) into the builder's, into the scratch's flips, and the blocks of
    /// the row the pool stores: what insert_built and find_built with a hint share.
    std::size_t flips_to_parent(const Unpacked& unpacked, const SuccessorHint<GroundTag>& hint) const;

    typename Context::ArraySet* m_array_set;
    /// The blocks of the task's derived atoms.
    std::size_t m_num_blocks;
    StorageScratch* m_scratch;
};

}

#endif
