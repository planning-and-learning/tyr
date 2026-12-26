// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/storages/policies/lifted/bitset.hpp"

#include "../blocks.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/storages/atom_storage_builder.hpp"
#include "tyr/planning/states/storages/atom_storage_data.hpp"
#include "tyr/planning/states/storages/fact_storage_data.hpp"
#include "tyr/planning/states/storages/lifted/fact_storage_builder.hpp"
#include "tyr/planning/states/successor_hint.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>

namespace tyr::planning
{
template<typename S, typename Context>
BitBlocksRepository<S, Context>::BitBlocksRepository(Context& ctx, StorageScratch& scratch) : m_block_vectors(&ctx.block_vectors), m_scratch(&scratch)
{
}

template<typename S, typename Context>
void BitBlocksRepository<S, Context>::pack(std::span<const urd::word_t> words, Blocks& blocks)
{
    blocks.resize(num_blocks(words));
    for (std::size_t i = 0; i < blocks.size(); ++i)
        blocks[i] = block_of(words, i);
}

template<typename S, typename Context>
auto BitBlocksRepository<S, Context>::find(const urd::data<S>& record) const -> Key
{
    auto blocks = Blocks();
    pack(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()), blocks);
    return Key(m_block_vectors->find(blocks));
}

template<typename S, typename Context>
auto BitBlocksRepository<S, Context>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    pack(unpacked.indices.significant_words(), m_scratch->row);
    const auto [handle, inserted] = m_block_vectors->insert(m_scratch->row);
    return { Key(handle), inserted };
}

template<typename S, typename Context>
std::size_t BitBlocksRepository<S, Context>::flips_to_parent(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) const
{
    const auto to = unpacked.indices.significant_words();
    const auto size = num_blocks(to);
    auto& flips = m_scratch->flips;
    flips.clear();
    if constexpr (std::same_as<S, FactStorage<LiftedTag>>)
    {
        // Fluent variables are binary, one bit each: every change flips its variable's.
        for (const auto& change : hint.delta->fluents)
        {
            const auto bit = std::size_t { change.variable.value };
            flips.push_back(urd::block_flip { static_cast<std::uint32_t>(bit / bits_per_block), Block { 1 } << (bit % bits_per_block) });
        }
        normalize_flips(flips, size);
    }
    else
        append_flips(urd::built(hint.parent_state->atom_storage).indices.significant_words(), to, size, flips);
    return size;
}

template<typename S, typename Context>
auto BitBlocksRepository<S, Context>::insert_built(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) -> std::pair<Key, bool>
{
    const auto size = flips_to_parent(unpacked, hint);
    const auto [handle, inserted] = insert_flips(*m_block_vectors, parent_key<S>(hint).value, size, *m_scratch);
    return { Key(handle), inserted };
}

template<typename S, typename Context>
auto BitBlocksRepository<S, Context>::find_built(const Unpacked& unpacked) const -> Key
{
    pack(unpacked.indices.significant_words(), m_scratch->row);
    return Key(m_block_vectors->find(m_scratch->row));
}

template<typename S, typename Context>
auto BitBlocksRepository<S, Context>::find_built(const Unpacked& unpacked, const SuccessorHint<LiftedTag>& hint) const -> Key
{
    const auto size = flips_to_parent(unpacked, hint);
    return Key(find_flips(*m_block_vectors, parent_key<S>(hint).value, size, *m_scratch));
}

template<typename S, typename Context>
void BitBlocksRepository<S, Context>::unpack(const Handle& packed, Unpacked& unpacked) const
{ read(packed, unpacked.indices, m_scratch->row); }

template<typename S, typename Context>
StateBits BitBlocksRepository<S, Context>::unpack(Key key) const
{
    auto bits = StateBits();
    auto blocks = Blocks();
    read(key.value, bits, blocks);
    return bits;
}

template<typename S, typename Context>
void BitBlocksRepository<S, Context>::read(const Handle& packed, StateBits& bits, Blocks& blocks) const
{
    assign_blocks(bits, stored_blocks(*m_block_vectors, packed, m_block_vectors->row_size(packed), blocks));
}

template class BitBlocksRepository<FactStorage<LiftedTag>, StateStorageContext<LiftedTag, StateStoragePolicy<LiftedTag>, true>>;
template class BitBlocksRepository<AtomStorage<LiftedTag>, StateStorageContext<LiftedTag, StateStoragePolicy<LiftedTag>, true>>;

}
