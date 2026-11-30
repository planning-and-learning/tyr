// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_TEMPORAL_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_TEMPORAL_HPP_

#include "tyr/planning/states/storages/state_storage.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning
{

/// Temporal parts, in every storage policy, are stored in the context's TemporalSet.
template<TaskKind Kind, typename Context>
struct StorageSet<TemporalStorage<Kind>, Context>
{
    using type = typename Context::TemporalSet;
};

/// Temporal parts, in every storage policy, packed into word sequences in the context's TemporalSet, each stored whole:
/// a successor's projected network shares nothing to speak of with its parent's. Empty parts (every classical state's)
/// are stored once, at construction: finding, storing and reading them packs nothing.
template<TaskKind Kind, typename Tag, bool ThreadSafe>
class StateComponentRepository<TemporalStorage<Kind>, Tag, ThreadSafe>
{
public:
    using Context = StateStorageContext<Kind, Tag, ThreadSafe>;
    using Unpacked = urd::builder<TemporalStorage<Kind>, StateRepository<Kind>>;
    using Handle = typename Context::TemporalSet::handle_type;
    using Key = urd::key<TemporalStorage<Kind>>;

    explicit StateComponentRepository(Context& ctx);

    /// The store of a state repository's temporal parts (urd's InsertsRecordsOf, FindsRecordsOf, HandsOutRecordsOf,
    /// ContainsKeysOf): a record, stored once under its handle.
    template<typename Make>
    std::pair<Key, bool> insert(const urd::data<TemporalStorage<Kind>>& record, Make&& /*make*/)
    {
        const auto [handle, inserted] = m_temporals->insert(record.parts.words);
        return { Key(handle), inserted };
    }

    [[nodiscard]] Key find(const urd::data<TemporalStorage<Kind>>& record) const { return Key(m_temporals->find(record.parts.words)); }

    [[nodiscard]] StoredStorage<TemporalStorage<Kind>, StateComponentRepository> operator[](Key key) const noexcept { return { *this, key }; }

    /// Every handle of its kind names a storage of this pool: the state repository's workers share one pool, not layered.
    [[nodiscard]] bool contains(Key /*key*/) const noexcept { return true; }

    /// A stored temporal part, in its built form (StoredStorage's fields).
    [[nodiscard]] TemporalParts unpack(Key key) const;

    /// The temporal parts in its pool: its set's rows, none below it (not layered: urd::count_at's size and base).
    [[nodiscard]] std::size_t size() const noexcept { return m_temporals->size(); }

    [[nodiscard]] std::size_t base() const noexcept { return 0; }

    /// Its own memory (urd::memory_usage): its packing buffer; its pool's set is its state repository's (memory_usage()).
    static constexpr auto memory_members() noexcept { return urd::Members<&StateComponentRepository::m_words> {}; }

    /// Interns a builder (urd's insert_built): its key, and whether it was stored now.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked);

    /// The key of a builder's temporal part, where it is stored; else none: nothing is stored (urd's find_built). Stored
    /// whole, it is looked up whole: a parent's part is no hint.
    [[nodiscard]] std::optional<Key> find_built(const Unpacked& unpacked) const;

    void unpack(const Handle& packed, Unpacked& unpacked) const;

    /// Reads its stored storage of a key into a builder (urd's unpack_built).
    void unpack_built(Key key, Unpacked& unpacked) const { unpack(key.value, unpacked); }

private:
    /// A builder's temporal part packed into m_words: what insert_built stores and find_built looks up.
    const TemporalWords& packed(const Unpacked& unpacked) const;

    typename Context::TemporalSet* m_temporals;
    /// The handle of the empty parts.
    Handle m_empty;
    mutable TemporalWords m_words;
};

}

#endif
