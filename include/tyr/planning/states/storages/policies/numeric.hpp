// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_NUMERIC_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_NUMERIC_HPP_

#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <optional>
#include <span>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// A state's numeric values made canonical before they are stored or looked up (ygg's prepare_for_insert): each value
/// by the float tolerance.
template<TaskKind Kind>
void canonicalize(urd::data<NumericStorage<Kind>>& record)
{
    for (auto& value : record.values)
        value = ygg::FloatTolerance<ygg::float_t>::canonicalize(value);
}

/// Numeric values, in every storage policy, are stored in the context's FloatVectorSet.
template<TaskKind Kind, typename Context>
struct StorageSet<NumericStorage<Kind>, Context>
{
    using type = typename Context::FloatVectorSet;
};

/// Numeric values, in every storage policy, as vectors in the context's FloatVectorSet.
template<TaskKind Kind, typename Tag, bool ThreadSafe>
class StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>
{
public:
    using Context = StateStorageContext<Kind, Tag, ThreadSafe>;
    using Unpacked = urd::builder<NumericStorage<Kind>, StateRepository<Kind>>;
    using Handle = typename Context::FloatVectorSet::handle_type;
    using Key = urd::key<NumericStorage<Kind>>;

    explicit StateComponentRepository(Context& ctx);

    /// The store of a state repository's numeric storages (urd's InsertsRecordsOf, FindsRecordsOf, HandsOutRecordsOf,
    /// ContainsKeysOf): a record, canonical (prepare_for_insert), stored once under its handle.
    template<typename Make>
    std::pair<Key, bool> insert(const urd::data<NumericStorage<Kind>>& record, Make&& /*make*/)
    {
        const auto [handle, inserted] = m_float_vectors->insert(record.values);
        return { Key(handle), inserted };
    }

    [[nodiscard]] Key find(const urd::data<NumericStorage<Kind>>& record) const { return Key(m_float_vectors->find(record.values)); }

    [[nodiscard]] StoredStorage<NumericStorage<Kind>, StateComponentRepository> operator[](Key key) const noexcept { return { *this, key }; }

    /// Every handle of its kind names a storage of this pool: the state repository's workers share one pool, not layered.
    [[nodiscard]] bool contains(Key /*key*/) const noexcept { return true; }

    /// A stored storage's values, in their built form (StoredStorage's fields).
    [[nodiscard]] std::vector<ygg::float_t> unpack(Key key) const;

    /// The storages in its pool: its set's rows, none below it (not layered: urd::count_at's size and base).
    [[nodiscard]] std::size_t size() const noexcept { return m_float_vectors->size(); }

    [[nodiscard]] std::size_t base() const noexcept { return 0; }

    /// Its own memory (urd::memory_usage): its buffers; its pool's set is its state repository's (memory_usage()).
    static constexpr auto memory_members() noexcept { return urd::Members<&StateComponentRepository::m_writes> {}; }

    /// Interns a builder (urd's insert_built): its key, and whether it was stored now. Its values are canonical already
    /// (its set writes them so, and a builder read out of a record or another builder holds a record's).
    std::pair<Key, bool> insert_built(const Unpacked& unpacked);

    /// Interns a successor's builder as the exact changes to its parent's (the hint). A pool with structural sharing
    /// rebuilds only the tree paths to changed values.
    std::pair<Key, bool> insert_built(const Unpacked& unpacked, const SuccessorHint<Kind>& hint);

    /// The key of a builder's values, where they are stored; else none: nothing is stored (urd's find_built).
    [[nodiscard]] std::optional<Key> find_built(const Unpacked& unpacked) const;

    /// Likewise, the values looked up as the changes to its parent's (the hint), as insert_built would store them: only
    /// the tree paths to changed values are looked up.
    [[nodiscard]] std::optional<Key> find_built(const Unpacked& unpacked, const SuccessorHint<Kind>& hint) const;

    void unpack(const Handle& packed, Unpacked& unpacked) const;

    /// Reads its stored storage of a key into a builder (urd's unpack_built).
    void unpack_built(Key key, Unpacked& unpacked) const { unpack(key.value, unpacked); }

private:
    /// The writes that turn the parent's values (the hint) into the builder's, into m_writes, where the parent has as
    /// many values (a write cannot grow a stored vector): whether it has. What insert_built and find_built with a hint
    /// share.
    bool writes_to_parent(const Unpacked& unpacked, const SuccessorHint<Kind>& hint) const;

    typename Context::FloatVectorSet* m_float_vectors;

    /// Its buffer of writes, reused by inserts and lookups alike.
    mutable urd::Store<urd::sequence<urd::Write<ygg::float_t>>> m_writes;
};

}

#endif
