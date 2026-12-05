// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/storages/policies/lifted/vectors.hpp"

#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/storages/atom_storage_builder.hpp"
#include "tyr/planning/states/storages/atom_storage_data.hpp"
#include "tyr/planning/states/storages/fact_storage_data.hpp"
#include "tyr/planning/states/storages/lifted/fact_storage_builder.hpp"
#include "tyr/planning/states/successor_hint.hpp"

#include <bit>
#include <concepts>
#include <cstddef>
#include <limits>
#include <span>

namespace tyr::planning
{
namespace
{
/// The key of a state's storage S (its fluent facts or derived atoms) in its parent's record (the hint).
template<typename S>
urd::key<S> parent_key(const SuccessorHint<LiftedTag>& hint)
{
    if constexpr (std::same_as<S, FactStorage<LiftedTag>>)
        return hint.parent->fact_storage;
    else
        return hint.parent->atom_storage;
}
}


template<typename U, typename Context>
BitPositionsRepository<U, Context>::BitPositionsRepository(Context& ctx) : m_uint_vectors(&ctx.uint_vectors)
{
}

template<typename U, typename Context>
void BitPositionsRepository<U, Context>::positions(std::span<const urd::word_t> words, urd::Store<urd::sequence<ygg::uint_t>>& result)
{
    result.clear();
    for (std::size_t w = 0; w < words.size(); ++w)
        for (auto word = words[w]; word != 0; word &= word - 1)
            result.push_back(static_cast<ygg::uint_t>(w * std::numeric_limits<urd::word_t>::digits + static_cast<std::size_t>(std::countr_zero(word))));
}

template<typename U, typename Context>
auto BitPositionsRepository<U, Context>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    positions(unpacked.indices.significant_words(), m_buffer);
    const auto [handle, inserted] = m_uint_vectors->insert(m_buffer);
    return { Key(handle), inserted };
}

template<typename U, typename Context>
auto BitPositionsRepository<U, Context>::find(const urd::data<U>& record) const -> Key
{
    auto buffer = urd::Store<urd::sequence<ygg::uint_t>>();
    positions(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()), buffer);
    return Key(m_uint_vectors->find(buffer));
}

template<typename U, typename Context>
bool BitPositionsRepository<U, Context>::writes_to_parent(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) const
{
    // A write cannot grow or shrink a stored row, so only rows with as many true positions as the parent go in as writes.
    const auto parent = parent_key<U>(hint).value;
    const auto& bits = unpacked.indices;
    if (bits.size() != m_uint_vectors->row_size(parent))
        return false;

    m_parent.resize(m_uint_vectors->row_size(parent));
    m_uint_vectors->copy(parent, m_parent);

    m_writes.clear();
    auto position = std::size_t { 0 };
    for (const auto i : bits)
    {
        if (m_parent[position] != i)
            m_writes.push_back(urd::Write<ygg::uint_t> { position, i });
        ++position;
    }
    return true;
}

template<typename U, typename Context>
auto BitPositionsRepository<U, Context>::insert_built(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) -> std::pair<Key, bool>
{
    if (!writes_to_parent(unpacked, hint))
        return insert_built(unpacked);
    const auto [handle, inserted] = m_uint_vectors->insert(parent_key<U>(hint).value, m_writes);
    return { Key(handle), inserted };
}

template<typename U, typename Context>
auto BitPositionsRepository<U, Context>::find_built(const Unpacked& unpacked) const -> std::optional<Key>
{
    positions(unpacked.indices.significant_words(), m_buffer);
    return found_key<U>(m_uint_vectors->find(m_buffer));
}

template<typename U, typename Context>
auto BitPositionsRepository<U, Context>::find_built(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) const -> std::optional<Key>
{
    if (!writes_to_parent(unpacked, hint))
        return find_built(unpacked);
    return found_key<U>(m_uint_vectors->find(parent_key<U>(hint).value, m_writes));
}

template<typename U, typename Context>
void BitPositionsRepository<U, Context>::unpack(const Handle& packed, Unpacked& unpacked) const
{ read(packed, unpacked.indices); }

template<typename U, typename Context>
StateBits BitPositionsRepository<U, Context>::unpack(Key key) const
{
    auto bits = StateBits();
    read(key.value, bits);
    return bits;
}

template<typename U, typename Context>
void BitPositionsRepository<U, Context>::read(const Handle& packed, StateBits& bits) const
{
    auto positions = urd::Store<urd::sequence<ygg::uint_t>>(m_uint_vectors->row_size(packed));
    m_uint_vectors->copy(packed, positions);

    bits.clear();
    bits.insert(positions.begin(), positions.end());
}

template class BitPositionsRepository<FactStorage<LiftedTag>, StateStorageContext<LiftedTag, StateStoragePolicyTag, true>>;
template class BitPositionsRepository<AtomStorage<LiftedTag>, StateStorageContext<LiftedTag, StateStoragePolicyTag, true>>;

}
