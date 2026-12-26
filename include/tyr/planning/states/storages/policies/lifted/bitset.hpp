// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_LIFTED_BITSET_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_LIFTED_BITSET_HPP_

// The storage context and pools of lifted states encoded as Dense, as trees or whole.
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_delta.hpp"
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

/// Fluent facts and derived atoms as the blocks of their bitsets, in one pool, numeric values as vectors; both in
/// pools with `Tags`.
template<typename... Tags, bool ThreadSafe>
struct StateStorageContext<LiftedTag, Vectors<Dense, Tags...>, ThreadSafe>
{
    using BlockVectorSet =
        urd::Pool<urd::Sequence<ygg::uint_t, urd::frozen>, BlocksTag<Tags>..., std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;
    using FloatVectorSet = urd::Pool<urd::Sequence<ygg::float_t, urd::frozen>, Tags..., std::conditional_t<ThreadSafe, urd::concurrent, urd::single_threaded>>;

    explicit StateStorageContext(const Task<LiftedTag>&) noexcept {}

    BlockVectorSet block_vectors;
    FloatVectorSet float_vectors;

    [[nodiscard]] size_t memory_usage() const noexcept { return urd::memory_usage(block_vectors) + urd::memory_usage(float_vectors); }
};

/// A bitset of a lifted state (S: its fluent facts or derived atoms) as the vector of its 32-bit blocks, cut after its
/// last nonzero one, so that equal bitsets are equal vectors. An atom's bit never moves, so in a pool of trees
/// a successor shares all but the paths to its changed blocks with its parent, whatever its length.
template<typename S, typename Context>
class BitBlocksRepository
{
public:
    using Unpacked = urd::builder<S, StateRepository<LiftedTag>>;
    using Handle = typename Context::BlockVectorSet::handle_type;
    using Key = urd::key<S>;

    BitBlocksRepository(Context& ctx, StorageScratch& scratch);

    /// The store of a state repository's storages of S (urd's InsertsRecordsOf, FindsRecordsOf, ContainsKeysOf; the
    /// derived pool hands its records out): a record's blocks, stored once under their handle.
    template<typename Make>
    std::pair<Key, bool> insert(const urd::data<S>& record, Make&& /*make*/)
    {
        pack(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()), m_scratch->row);
        const auto [handle, inserted] = m_block_vectors->insert(m_scratch->row);
        return { Key(handle), inserted };
    }

    [[nodiscard]] Key find(const urd::data<S>& record) const;

    /// Every handle of its kind names a storage of this pool: the state repository's workers share one pool, not layered.
    [[nodiscard]] bool contains(Key /*key*/) const noexcept { return true; }

    /// A stored storage's bits, in their built form.
    [[nodiscard]] StateBits unpack(Key key) const;

    /// The storages in its pool (its set is shared with the other bitset of the state, whose rows it counts too): its
    /// set's rows, none below it (not layered: urd::count_at's size and base).
    [[nodiscard]] std::size_t size() const noexcept { return m_block_vectors->size(); }

    [[nodiscard]] std::size_t base() const noexcept { return 0; }

    /// None of its own (urd::memory_usage): its set is its state repository's, its buffers its worker's.
    static constexpr auto memory_members() noexcept { return urd::Members<> {}; }

    /// Interns a builder (urd's insert_built): its key, and whether it was stored now.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked);

    /// Interns a successor's builder as flips of its parent's bits (the hint). A pool with structural sharing rebuilds
    /// only the tree paths to them.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint);

    /// The key of a builder's bits, where they are stored; else none: nothing is stored (urd's find_built).
    [[nodiscard]] Key find_built(const Unpacked& unpacked) const;

    /// Likewise, the bits looked up as flips of its parent's (the hint), as insert_built would store them.
    [[nodiscard]] Key find_built(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) const;

    void unpack(const Handle& packed, Unpacked& unpacked) const;

    /// Reads its stored storage of a key into a builder (urd's unpack_built).
    void unpack_built(Key key, Unpacked& unpacked) const { unpack(key.value, unpacked); }

private:
    using Blocks = urd::Sequence<ygg::uint_t>;

    /// The blocks of bits given by their words, up to the last nonzero one.
    static void pack(std::span<const urd::word_t> words, Blocks& blocks);
    /// A stored storage's bits, read into `bits` through `blocks`.
    void read(const Handle& packed, StateBits& bits, Blocks& blocks) const;
    /// The flips that turn the parent's bits (the hint) into the builder's, into the scratch's flips, and the builder's
    /// number of blocks: what insert_built and find_built with a hint share.
    [[nodiscard]] std::size_t flips_to_parent(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) const;

    typename Context::BlockVectorSet* m_block_vectors;
    StorageScratch* m_scratch;
};

template<typename... Tags, bool ThreadSafe>
class StateComponentRepository<FactStorage<LiftedTag>, Vectors<Dense, Tags...>, ThreadSafe> :
    public BitBlocksRepository<FactStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Dense, Tags...>, ThreadSafe>>
{
public:
    using BitBlocksRepository<FactStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Dense, Tags...>, ThreadSafe>>::BitBlocksRepository;

    [[nodiscard]] StoredStorage<FactStorage<LiftedTag>, StateComponentRepository> operator[](urd::key<FactStorage<LiftedTag>> key) const noexcept
    { return { *this, key }; }
};

template<typename... Tags, bool ThreadSafe>
class StateComponentRepository<AtomStorage<LiftedTag>, Vectors<Dense, Tags...>, ThreadSafe> :
    public BitBlocksRepository<AtomStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Dense, Tags...>, ThreadSafe>>
{
public:
    using BitBlocksRepository<AtomStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Dense, Tags...>, ThreadSafe>>::BitBlocksRepository;

    [[nodiscard]] StoredStorage<AtomStorage<LiftedTag>, StateComponentRepository> operator[](urd::key<AtomStorage<LiftedTag>> key) const noexcept
    { return { *this, key }; }
};

}

#endif
