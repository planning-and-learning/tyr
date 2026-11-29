// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_TREE_BITSET_FACT_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_TREE_BITSET_FACT_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/storages/policies/tags.hpp"
#include "tyr/planning/states/storages/policies/tree_bitset/block.hpp"
#include "tyr/planning/states/storages/policies/tree_bitset/context.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <concepts>
#include <optional>
#include <span>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::planning
{

/// Stores fluent facts as a bitset tree: ground tasks pack the FDR values bitwise into blocks, as in TreeVector;
/// lifted tasks store one bit per (binary) fluent variable.
template<TaskKind Kind, bool ThreadSafe>
class StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>
{
public:
    using Context = StateStorageContext<Kind, TreeBitset, ThreadSafe>;
    using Unpacked = urd::builder<FactStorage<Kind>, StateRepository<Kind>>;
    using Handle = typename Context::BitsetSet::handle_type;
    using Key = urd::key<FactStorage<Kind>>;

    explicit StateComponentRepository(Context& ctx);

    /// The store of a state repository's fluent fact storages (urd's InsertsRecordsOf, FindsRecordsOf,
    /// HandsOutRecordsOf, ContainsKeysOf): a record as its bitset tree, stored once under its handle.
    template<typename Make>
    std::pair<Key, bool> insert(const urd::data<FactStorage<Kind>>& record, Make&& /*make*/)
    {
        const auto [handle, inserted] = store(record);
        return { Key(handle), inserted };
    }

    [[nodiscard]] Key find(const urd::data<FactStorage<Kind>>& record) const;

    [[nodiscard]] StoredStorage<FactStorage<Kind>, StateComponentRepository> operator[](Key key) const noexcept { return { *this, key }; }

    /// Every handle of its kind names a storage of this pool: the state repository's workers share one pool, not layered.
    [[nodiscard]] bool contains(Key /*key*/) const noexcept { return true; }

    /// The built form of a storage: a ground state's values, a lifted state's bits.
    using Built = std::conditional_t<std::same_as<Kind, GroundTag>, std::vector<ygg::uint_t>, StateBits>;

    /// A stored storage's values or bits, in their built form.
    [[nodiscard]] Built unpack(Key key) const;

    /// The storages in its pool (its set is shared with the other bitset storage of the state, whose rows it counts too): its set's rows, none below it (not
    /// layered: urd::count_at's size and base).
    [[nodiscard]] std::size_t size() const noexcept { return m_context->bitsets.size(); }

    [[nodiscard]] std::size_t base() const noexcept { return 0; }

    /// Its own memory (urd::memory_usage): its buffers; its pool's set is its state repository's (memory_usage()).
    static constexpr auto memory_members() noexcept
    { return urd::Members<&StateComponentRepository::m_blocks, &StateComponentRepository::m_flips, &StateComponentRepository::m_bits> {}; }

    /// Interns a builder (urd's insert_built): its key, and whether it was stored now.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked);

    /// Interns a successor's builder as the exact changes to its parent's (the hint). Only the tree paths to changed
    /// blocks are rebuilt.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked, const SuccessorHint<Kind>& hint);

    /// The key of a builder's facts, where they are stored; else none: nothing is stored (urd's find_built). Its tree
    /// looked up bottom-up.
    [[nodiscard]] std::optional<Key> find_built(const Unpacked& unpacked) const;

    /// Likewise, the facts looked up as the changes to its parent's (the hint), as insert_built would store them: the
    /// parent's unchanged subtrees kept, only the paths to changed blocks looked up.
    [[nodiscard]] std::optional<Key> find_built(const Unpacked& unpacked, const SuccessorHint<Kind>& hint) const;

    void unpack(const Handle& packed, Unpacked& unpacked) const;

    /// Reads its stored storage of a key into a builder (urd's unpack_built).
    void unpack_built(Key key, Unpacked& unpacked) const { unpack(key.value, unpacked); }

private:
    /// A record stored: its values packed bitwise as blocks (ground), or its bits (lifted).
    std::pair<Handle, bool> store(const urd::data<FactStorage<Kind>>& record);

    /// The block flips of a successor's changes to its parent's facts (the hint), normalized, into m_flips: what
    /// insert_built and find_built with a hint share.
    void flips_to_parent(const SuccessorHint<Kind>& hint) const;

    Context* m_context;

    /// A lifted record's bits, as the dense set its pool takes (its buffer kept: the generic insert's only copy).
    StateBits m_bits;

    mutable urd::Store<urd::sequence<tree_bitset::Block>> m_blocks;
    mutable urd::Store<urd::sequence<tree_bitset::Flip>> m_flips;
};

}

#endif
