// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/storages/policies/ground/vectors.hpp"

#include "../blocks.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/storages/atom_storage_data.hpp"
#include "tyr/planning/states/storages/atom_storage_view.hpp"
#include "tyr/planning/states/storages/fact_storage_data.hpp"
#include "tyr/planning/states/storages/fact_storage_view.hpp"
#include "tyr/planning/states/storages/numeric_storage_view.hpp"
#include "tyr/planning/states/successor_hint.hpp"
#include "tyr/planning/states/timeline_view.hpp"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <urd/bits.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{
namespace
{
using Blocks = urd::Sequence<ygg::uint_t>;

/// The row a pool stores for `blocks`: all of them, or as a tree, those up to the last nonzero one.
template<typename ArraySet>
std::span<const ygg::uint_t> stored_row(std::span<const ygg::uint_t> blocks)
{
    if constexpr (!HoldsWholeRows<ArraySet>)
        while (!blocks.empty() && blocks.back() == 0)
            blocks = blocks.first(blocks.size() - 1);
    return blocks;
}

/// The number of blocks of `values`, packed bitwise, up to the last nonzero one.
std::size_t num_packed_blocks(const StateLayout<GroundTag>& layout, std::span<const ygg::uint_t> values)
{
    for (auto i = values.size(); i-- > 0;)
        if (values[i] != 0)
        {
            const auto& info = layout.fluent_infos[i];
            return info.begin + urd::bits::ceil_div(info.offset + static_cast<std::size_t>(std::bit_width(values[i])), bits_per_block);
        }
    return 0;
}
}

template<typename... Tags, bool ThreadSafe>
StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::StateComponentRepository(Context& ctx, StorageScratch& scratch) :
    m_array_set(&ctx.fluent_array_set),
    m_layout(&ctx.layout),
    m_scratch(&scratch)
{
}

template<typename... Tags, bool ThreadSafe>
void StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::pack(std::span<const ygg::uint_t> values,
                                                                                                 urd::Sequence<ygg::uint_t>& blocks) const
{
    const auto& infos = m_layout->fluent_infos;

    blocks.assign(m_layout->fluent_num_blocks, ygg::uint_t { 0 });
    for (ygg::uint_t i = 0; i < infos.size(); ++i)
        urd::bits::int_reference(std::span(blocks).subspan(infos[i].begin), infos[i].offset, infos[i].length) = values[i];
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    pack(std::span<const ygg::uint_t>(unpacked.values), m_scratch->row);
    const auto [handle, inserted] = m_array_set->insert(stored_row<typename Context::ArraySet>(m_scratch->row));
    return { Key(handle), inserted };
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::store(const urd::data<FactStorage<GroundTag>>& record)
    -> std::pair<Key, bool>
{
    pack(std::span<const ygg::uint_t>(record.values.data(), record.values.size()), m_scratch->row);
    const auto [handle, inserted] = m_array_set->insert(stored_row<typename Context::ArraySet>(m_scratch->row));
    return { Key(handle), inserted };
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::find(const urd::data<FactStorage<GroundTag>>& record) const -> Key
{
    auto blocks = Blocks();
    pack(std::span<const ygg::uint_t>(record.values.data(), record.values.size()), blocks);
    return Key(m_array_set->find(stored_row<typename Context::ArraySet>(blocks)));
}

template<typename... Tags, bool ThreadSafe>
std::size_t StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::flips_to_parent(const Unpacked& unpacked,
                                                                                                                   const SuccessorHint<GroundTag>& hint) const
{
    const auto size = HoldsWholeRows<typename Context::ArraySet> ? std::size_t { m_layout->fluent_num_blocks } :
                                                                   num_packed_blocks(*m_layout, std::span<const ygg::uint_t>(unpacked.values));
    // XOR-ing old and new value into a variable's bits turns its old encoding into the new one.
    auto& flips = m_scratch->flips;
    flips.clear();
    for (const auto& change : hint.delta->fluents)
    {
        const auto& info = m_layout->fluent_infos[change.variable.value];
        append_int_flips(info.begin, info.offset, info.length, static_cast<ygg::uint_t>(change.from.value ^ change.to.value), flips);
    }
    normalize_flips(flips, size);
    return size;
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::insert_built(const Unpacked& unpacked,
                                                                                                         const SuccessorHint<GroundTag>& hint)
    -> std::pair<Key, bool>
{
    const auto size = flips_to_parent(unpacked, hint);
    const auto [handle, inserted] = insert_flips(*m_array_set, hint.parent->fact_storage.value, size, *m_scratch);
    return { Key(handle), inserted };
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::find_built(const Unpacked& unpacked) const -> Key
{
    pack(std::span<const ygg::uint_t>(unpacked.values), m_scratch->row);
    return Key(m_array_set->find(stored_row<typename Context::ArraySet>(m_scratch->row)));
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::find_built(const Unpacked& unpacked,
                                                                                                       const SuccessorHint<GroundTag>& hint) const -> Key
{
    const auto size = flips_to_parent(unpacked, hint);
    return Key(find_flips(*m_array_set, hint.parent->fact_storage.value, size, *m_scratch));
}

template<typename... Tags, bool ThreadSafe>
void StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::read(const Handle& packed,
                                                                                                 urd::Sequence<ygg::uint_t>& values,
                                                                                                 urd::Sequence<ygg::uint_t>& blocks) const
{
    const auto& infos = m_layout->fluent_infos;
    const auto data = stored_blocks(*m_array_set, packed, m_layout->fluent_num_blocks, blocks);

    values.resize(infos.size());
    for (ygg::uint_t i = 0; i < infos.size(); ++i)
        values[i] = urd::bits::read_int<ygg::uint_t>(data.subspan(infos[i].begin), infos[i].offset, infos[i].length);
}

template<typename... Tags, bool ThreadSafe>
void StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::unpack(const Handle& packed, Unpacked& unpacked) const
{ read(packed, unpacked.values, m_scratch->row); }

template<typename... Tags, bool ThreadSafe>
urd::Sequence<ygg::uint_t> StateComponentRepository<FactStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::unpack(Key key) const
{
    auto values = urd::Sequence<ygg::uint_t>();
    auto blocks = Blocks();
    read(key.value, values, blocks);
    return values;
}

template<typename... Tags, bool ThreadSafe>
StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::StateComponentRepository(Context& ctx, StorageScratch& scratch) :
    m_array_set(&ctx.derived_array_set),
    m_num_blocks(urd::bits::ceil_div(std::size_t { ctx.layout.derived_num_bits }, bits_per_block)),
    m_scratch(&scratch)
{
}

template<typename... Tags, bool ThreadSafe>
void StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::pack(std::span<const urd::word_t> words,
                                                                                                 urd::Sequence<ygg::uint_t>& blocks) const
{
    blocks.resize(m_num_blocks);
    for (std::size_t i = 0; i < blocks.size(); ++i)
        blocks[i] = block_of(words, i);
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    pack(unpacked.indices.significant_words(), m_scratch->row);
    const auto [handle, inserted] = m_array_set->insert(stored_row<typename Context::ArraySet>(m_scratch->row));
    return { Key(handle), inserted };
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::store(const urd::data<AtomStorage<GroundTag>>& record)
    -> std::pair<Key, bool>
{
    pack(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()), m_scratch->row);
    const auto [handle, inserted] = m_array_set->insert(stored_row<typename Context::ArraySet>(m_scratch->row));
    return { Key(handle), inserted };
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::find(const urd::data<AtomStorage<GroundTag>>& record) const -> Key
{
    auto blocks = Blocks();
    pack(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()), blocks);
    return Key(m_array_set->find(stored_row<typename Context::ArraySet>(blocks)));
}

template<typename... Tags, bool ThreadSafe>
std::size_t StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::flips_to_parent(const Unpacked& unpacked,
                                                                                                                   const SuccessorHint<GroundTag>& hint) const
{
    const auto to = unpacked.indices.significant_words();
    const auto size = HoldsWholeRows<typename Context::ArraySet> ? m_num_blocks : num_blocks(to);
    m_scratch->flips.clear();
    append_flips(urd::built(hint.parent_state->atom_storage).indices.significant_words(), to, size, m_scratch->flips);
    return size;
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::insert_built(const Unpacked& unpacked,
                                                                                                         const SuccessorHint<GroundTag>& hint)
    -> std::pair<Key, bool>
{
    const auto size = flips_to_parent(unpacked, hint);
    const auto [handle, inserted] = insert_flips(*m_array_set, hint.parent->atom_storage.value, size, *m_scratch);
    return { Key(handle), inserted };
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::find_built(const Unpacked& unpacked) const -> Key
{
    pack(unpacked.indices.significant_words(), m_scratch->row);
    return Key(m_array_set->find(stored_row<typename Context::ArraySet>(m_scratch->row)));
}

template<typename... Tags, bool ThreadSafe>
auto StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::find_built(const Unpacked& unpacked,
                                                                                                       const SuccessorHint<GroundTag>& hint) const -> Key
{
    const auto size = flips_to_parent(unpacked, hint);
    return Key(find_flips(*m_array_set, hint.parent->atom_storage.value, size, *m_scratch));
}

template<typename... Tags, bool ThreadSafe>
void StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::unpack(const Handle& packed, Unpacked& unpacked) const
{ read(packed, unpacked.indices, m_scratch->row); }

template<typename... Tags, bool ThreadSafe>
StateBits StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::unpack(Key key) const
{
    auto bits = StateBits();
    auto blocks = Blocks();
    read(key.value, bits, blocks);
    return bits;
}

template<typename... Tags, bool ThreadSafe>
void StateComponentRepository<AtomStorage<GroundTag>, Vectors<Dense, Tags...>, ThreadSafe>::read(const Handle& packed,
                                                                                                 StateBits& bits,
                                                                                                 urd::Sequence<ygg::uint_t>& blocks) const
{ assign_blocks(bits, stored_blocks(*m_array_set, packed, m_num_blocks, blocks)); }

template class StateComponentRepository<FactStorage<GroundTag>, StateStoragePolicy<GroundTag>, true>;
template class StateComponentRepository<AtomStorage<GroundTag>, StateStoragePolicy<GroundTag>, true>;

}
