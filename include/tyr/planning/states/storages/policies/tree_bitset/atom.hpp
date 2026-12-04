// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_TREE_BITSET_ATOM_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_TREE_BITSET_ATOM_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/policies/tags.hpp"
#include "tyr/planning/states/storages/policies/tree_bitset/block.hpp"
#include "tyr/planning/states/storages/policies/tree_bitset/context.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <optional>
#include <span>
#include <urd/elements/flat_containers.hpp>
#include <urd/repr/pools/tree_bitset.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::planning
{

/// Stores derived atoms, a dense set in ground and lifted tasks alike, as a bitset tree, by its words.
template<TaskKind Kind, bool ThreadSafe>
class StateComponentRepository<AtomStorage<Kind>, TreeBitset, ThreadSafe>
{
public:
    using Context = StateStorageContext<Kind, TreeBitset, ThreadSafe>;
    using Unpacked = urd::builder<AtomStorage<Kind>, StateRepository<Kind>>;
    using Handle = typename Context::BitsetSet::handle_type;
    using Key = urd::key<AtomStorage<Kind>>;

    explicit StateComponentRepository(Context& ctx);

    /// The store of a state repository's derived atom storages (urd's InsertsRecordsOf, FindsRecordsOf,
    /// HandsOutRecordsOf, ContainsKeysOf): a record's words as a bitset tree, stored once under its handle.
    template<typename Make>
    std::pair<Key, bool> insert(const urd::data<AtomStorage<Kind>>& record, Make&& /*make*/)
    {
        m_bits.assign_words(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()));
        const auto [handle, inserted] = m_context->bitsets.insert(m_bits);
        return { Key(handle), inserted };
    }

    [[nodiscard]] Key find(const urd::data<AtomStorage<Kind>>& record) const
    {
        auto bits = StateBits();
        bits.assign_words(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()));
        return Key(m_context->bitsets.find(bits));
    }

    [[nodiscard]] StoredStorage<AtomStorage<Kind>, StateComponentRepository> operator[](Key key) const noexcept { return { *this, key }; }

    /// Every handle of its kind names a storage of this pool: the state repository's workers share one pool, not layered.
    [[nodiscard]] bool contains(Key /*key*/) const noexcept { return true; }

    /// A stored storage's bits, in their built form.
    [[nodiscard]] StateBits unpack(Key key) const;

    /// The storages in its pool (its set is shared with the other bitset storage of the state, whose rows it counts too): its set's rows, none below it (not
    /// layered: urd::count_at's size and base).
    [[nodiscard]] std::size_t size() const noexcept { return m_context->bitsets.size(); }

    [[nodiscard]] std::size_t base() const noexcept { return 0; }

    /// Its own memory (urd::memory_usage): its buffers; its pool's set is its state repository's (memory_usage()).
    static constexpr auto memory_members() noexcept { return urd::Members<&StateComponentRepository::m_flips, &StateComponentRepository::m_bits> {}; }

    /// Interns a builder (urd's insert_built): its key, and whether it was stored now.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked);

    /// Interns a successor's builder as a delta to its parent's (the hint). Derived atoms are recomputed per state, so the
    /// changed blocks are found by comparing both rows' words.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked, const SuccessorHint<Kind>& hint);

    /// The key of a builder's derived atoms, where they are stored; else none: nothing is stored (urd's find_built).
    /// Its tree looked up bottom-up.
    [[nodiscard]] std::optional<Key> find_built(const Unpacked& unpacked) const;

    /// Likewise, the atoms looked up as the blocks in which they differ from its parent's (the hint), as insert_built
    /// would store them: the parent's unchanged subtrees kept, only the paths to changed blocks looked up.
    [[nodiscard]] std::optional<Key> find_built(const Unpacked& unpacked, const SuccessorHint<Kind>& hint) const;

    void unpack(const Handle& packed, Unpacked& unpacked) const;

    /// Reads its stored storage of a key into a builder (urd's unpack_built).
    void unpack_built(Key key, Unpacked& unpacked) const { unpack(key.value, unpacked); }

private:
    /// One flip per block in which the builder's atoms differ from its parent's (the hint), by increasing position,
    /// into m_flips: what insert_built and find_built with a hint share.
    void flips_to_parent(const Unpacked& unpacked, const SuccessorHint<Kind>& hint) const;

    Context* m_context;

    /// A record's bits, as the dense set its pool takes (its buffer kept: the generic insert's only copy).
    StateBits m_bits;

    mutable urd::Store<urd::sequence<tree_bitset::Flip>> m_flips;
};

}

#endif
