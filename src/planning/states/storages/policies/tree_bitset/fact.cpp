// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/storages/policies/tree_bitset/fact.hpp"

#include "../tree_bitset.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/storages/fact_storage_data.hpp"
#include "tyr/planning/states/storages/ground/fact_storage_builder.hpp"
#include "tyr/planning/states/storages/lifted/fact_storage_builder.hpp"
#include "tyr/planning/states/successor_hint.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <concepts>
#include <span>
#include <urd/bits.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning
{
namespace
{
using Blocks = urd::Store<urd::sequence<tree_bitset::Block>>;
using Flips = urd::Store<urd::sequence<tree_bitset::Flip>>;

/// A ground state's values packed bitwise into blocks (the task's layout), trimmed to the last nonzero block.
void pack_facts(const StateLayout<GroundTag>& layout, std::span<const ygg::uint_t> values, Blocks& blocks)
{
    const auto& infos = layout.fluent_infos;
    blocks.assign(layout.fluent_num_blocks, tree_bitset::Block { 0 });
    for (ygg::uint_t i = 0; i < infos.size(); ++i)
        urd::bits::write_int(std::span(blocks).subspan(infos[i].begin), static_cast<tree_bitset::Block>(values[i]), infos[i].offset, infos[i].length);

    trim_trailing_zero_blocks(blocks);
}

/// XOR-ing old and new value into a variable's bits turns its old encoding into the new one.
void append_flips(const StateLayout<GroundTag>& layout, const StateDelta::FluentChange& change, Flips& flips)
{
    const auto& info = layout.fluent_infos[static_cast<ygg::uint_t>(change.variable.value)];
    append_int_flips(info.begin, info.offset, info.length, static_cast<tree_bitset::Block>(change.from.value ^ change.to.value), flips);
}

/// Lifted fluent variables are binary and stored as one bit each, so every change flips the variable's bit.
void append_flips(const StateLayout<LiftedTag>&, const StateDelta::FluentChange& change, Flips& flips)
{
    const auto bit = static_cast<ygg::uint_t>(change.variable.value);
    flips.push_back(
        tree_bitset::Flip { static_cast<ygg::uint_t>(bit / tree_bitset::bits_per_block), tree_bitset::Block { 1 } << (bit % tree_bitset::bits_per_block) });
}

template<typename Set>
void unpack_facts(const Set& bitsets,
                  const StateLayout<GroundTag>& layout,
                  typename Set::handle_type packed,
                  urd::Store<urd::sequence<ygg::uint_t>>& values,
                  Blocks& blocks)
{
    const auto& infos = layout.fluent_infos;
    blocks.assign(layout.fluent_num_blocks, tree_bitset::Block { 0 });
    bitsets.read_blocks(packed, std::span(blocks).first(packed.size));

    values.resize(infos.size());
    for (ygg::uint_t i = 0; i < infos.size(); ++i)
        values[i] =
            static_cast<ygg::uint_t>(urd::bits::read_int<tree_bitset::Block>(std::span(blocks).subspan(infos[i].begin), infos[i].offset, infos[i].length));
}

template<typename Set>
void unpack_facts(const Set& bitsets, const StateLayout<LiftedTag>&, typename Set::handle_type packed, StateBits& bits, Blocks&)
{ bitsets.copy(packed, bits); }
}

template<TaskKind Kind, bool ThreadSafe>
StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::StateComponentRepository(Context& ctx) : m_context(&ctx)
{
}

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        pack_facts(m_context->layout, std::span<const ygg::uint_t>(unpacked.values), m_blocks);
        const auto [handle, inserted] = m_context->bitsets.insert_blocks(m_blocks);
        return { Key(handle), inserted };
    }
    else
    {
        const auto [handle, inserted] = m_context->bitsets.insert(unpacked.indices);
        return { Key(handle), inserted };
    }
}

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::store(const urd::data<FactStorage<Kind>>& record) -> std::pair<Handle, bool>
{
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        pack_facts(m_context->layout, std::span<const ygg::uint_t>(record.values.data(), record.values.size()), m_blocks);
        return m_context->bitsets.insert_blocks(m_blocks);
    }
    else
    {
        m_bits.assign_words(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()));
        return m_context->bitsets.insert(m_bits);
    }
}

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::find(const urd::data<FactStorage<Kind>>& record) const -> Key
{
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        auto blocks = Blocks();
        pack_facts(m_context->layout, std::span<const ygg::uint_t>(record.values.data(), record.values.size()), blocks);
        return Key(m_context->bitsets.find_blocks(blocks));
    }
    else
    {
        auto bits = StateBits();
        bits.assign_words(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()));
        return Key(m_context->bitsets.find(bits));
    }
}

template<TaskKind Kind, bool ThreadSafe>
void StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::flips_to_parent(const SuccessorHint<Kind>& hint) const
{
    m_flips.clear();
    for (const auto& change : hint.delta->fluents)
        append_flips(m_context->layout, change, m_flips);
    normalize_flips(m_flips);
}

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::insert_built(const Unpacked& /*unpacked*/, const SuccessorHint<Kind>& hint)
    -> std::pair<Key, bool>
{
    flips_to_parent(hint);
    const auto [handle, inserted] = m_context->bitsets.insert_flips(hint.parent->fact_storage.value, m_flips);
    return { Key(handle), inserted };
}

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::find_built(const Unpacked& unpacked) const -> std::optional<Key>
{
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        pack_facts(m_context->layout, std::span<const ygg::uint_t>(unpacked.values), m_blocks);
        return found_key<FactStorage<Kind>>(m_context->bitsets.find_blocks(m_blocks));
    }
    else
        return found_key<FactStorage<Kind>>(m_context->bitsets.find(unpacked.indices));
}

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::find_built(const Unpacked& /*unpacked*/, const SuccessorHint<Kind>& hint) const
    -> std::optional<Key>
{
    flips_to_parent(hint);
    return found_key<FactStorage<Kind>>(m_context->bitsets.find_flips(hint.parent->fact_storage.value, m_flips));
}

template<TaskKind Kind, bool ThreadSafe>
void StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::unpack(const Handle& packed, Unpacked& unpacked) const
{
    if constexpr (std::same_as<Kind, GroundTag>)
        unpack_facts(m_context->bitsets, m_context->layout, packed, unpacked.values, m_blocks);
    else
        unpack_facts(m_context->bitsets, m_context->layout, packed, unpacked.indices, m_blocks);
}

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::unpack(Key key) const -> Built
{
    auto built = Built();
    auto blocks = Blocks();
    unpack_facts(m_context->bitsets, m_context->layout, key.value, built, blocks);
    return built;
}

template class StateComponentRepository<FactStorage<GroundTag>, StateStoragePolicyTag, true>;
template class StateComponentRepository<FactStorage<LiftedTag>, StateStoragePolicyTag, true>;

}
