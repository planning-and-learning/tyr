// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_LIFTED_VECTORS_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_LIFTED_VECTORS_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/storages/policies/lifted/context.hpp"
#include "tyr/planning/states/storages/policies/tags.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <optional>
#include <span>
#include <type_traits>
#include <urd/memory.hpp>
#include <urd/repr/pools/pools.hpp>
#include <urd/repr/pools/tree_vector.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// A bitset of a lifted state (S: its fluent facts or derived atoms, the state record's member ParentKey its key) as the
/// vector of its true positions.
template<typename S, typename Context, urd::key<S> urd::data<State<LiftedTag>>::* ParentKey>
class BitPositionsRepository
{
public:
    using Unpacked = urd::builder<S, StateRepository<LiftedTag>>;
    using Handle = typename Context::UintVectorSet::handle_type;
    using Key = urd::key<S>;

    explicit BitPositionsRepository(Context& ctx);

    /// The store of a state repository's storages of S (urd's InsertsRecordsOf, FindsRecordsOf, ContainsKeysOf; the
    /// derived pool hands its records out): a record's true positions, stored once under their handle.
    template<typename Make>
    std::pair<Key, bool> insert(const urd::data<S>& record, Make&& /*make*/)
    {
        positions(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()), m_buffer);
        const auto [handle, inserted] = m_uint_vectors->insert(m_buffer);
        return { Key(handle), inserted };
    }

    [[nodiscard]] Key find(const urd::data<S>& record) const;

    /// Every handle of its kind names a storage of this pool: the state repository's workers share one pool, not layered.
    [[nodiscard]] bool contains(Key /*key*/) const noexcept { return true; }

    /// A stored storage's bits, in their built form.
    [[nodiscard]] StateBits unpack(Key key) const;

    /// The storages in its pool: its set's rows, none below it (not layered: urd::count_at's size and base).
    [[nodiscard]] std::size_t size() const noexcept { return m_uint_vectors->size(); }

    [[nodiscard]] std::size_t base() const noexcept { return 0; }

    /// Its own memory (urd::memory_usage): its buffers; its pool's set is its state repository's (memory_usage()).
    static constexpr auto memory_members() noexcept
    { return urd::Members<&BitPositionsRepository::m_buffer, &BitPositionsRepository::m_parent, &BitPositionsRepository::m_writes> {}; }

    /// Interns a builder (urd's insert_built): its key, and whether it was stored now.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked);

    /// Interns a successor's builder as writes to its parent's (the hint) where it has as many true positions; else in
    /// full. The positions to write are found by comparing with the parent's, so the changes are not needed.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint);

    /// The key of a builder's bits, where they are stored; else none: nothing is stored (urd's find_built).
    [[nodiscard]] std::optional<Key> find_built(const Unpacked& unpacked) const;

    /// Likewise, the bits looked up as writes to its parent's (the hint) where it has as many true positions, as
    /// insert_built would store them; else in full.
    [[nodiscard]] std::optional<Key> find_built(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) const;

    void unpack(const Handle& packed, Unpacked& unpacked) const;

    /// Reads its stored storage of a key into a builder (urd's unpack_built).
    void unpack_built(Key key, Unpacked& unpacked) const { unpack(key.value, unpacked); }

private:
    /// The true positions of bits given by their words, ascending.
    static void positions(std::span<const urd::word_t> words, urd::Store<urd::sequence<ygg::uint_t>>& result);
    /// A stored storage's bits, read into `bits`.
    void read(const Handle& packed, StateBits& bits) const;
    /// The writes that turn the parent's true positions (the hint) into the builder's, into m_writes, where it has as
    /// many (a write cannot grow or shrink a stored row): whether it has. What insert_built and find_built with a hint
    /// share; the positions to write are found by comparing with the parent's, so the changes are not needed.
    bool writes_to_parent(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) const;

    typename Context::UintVectorSet* m_uint_vectors;

    /// Its buffers, reused by inserts and lookups alike.
    mutable urd::Store<urd::sequence<ygg::uint_t>> m_buffer;
    mutable urd::Store<urd::sequence<ygg::uint_t>> m_parent;
    mutable urd::Store<urd::sequence<urd::Write<ygg::uint_t>>> m_writes;
};

template<typename... Tags, bool ThreadSafe>
class StateComponentRepository<FactStorage<LiftedTag>, Vectors<Tags...>, ThreadSafe> :
    public BitPositionsRepository<FactStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Tags...>, ThreadSafe>, &urd::data<State<LiftedTag>>::fact_storage>
{
public:
    using BitPositionsRepository<FactStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Tags...>, ThreadSafe>, &urd::data<State<LiftedTag>>::fact_storage>::BitPositionsRepository;

    [[nodiscard]] StoredStorage<FactStorage<LiftedTag>, StateComponentRepository> operator[](urd::key<FactStorage<LiftedTag>> key) const noexcept
    { return { *this, key }; }
};

template<typename... Tags, bool ThreadSafe>
class StateComponentRepository<AtomStorage<LiftedTag>, Vectors<Tags...>, ThreadSafe> :
    public BitPositionsRepository<AtomStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Tags...>, ThreadSafe>, &urd::data<State<LiftedTag>>::atom_storage>
{
public:
    using BitPositionsRepository<AtomStorage<LiftedTag>, StateStorageContext<LiftedTag, Vectors<Tags...>, ThreadSafe>, &urd::data<State<LiftedTag>>::atom_storage>::BitPositionsRepository;

    [[nodiscard]] StoredStorage<AtomStorage<LiftedTag>, StateComponentRepository> operator[](urd::key<AtomStorage<LiftedTag>> key) const noexcept
    { return { *this, key }; }
};

}

#endif
