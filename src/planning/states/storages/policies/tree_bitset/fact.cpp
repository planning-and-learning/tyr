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

/// Stores facts in the bitset set: a ground state's values packed into blocks (the task's layout), a lifted state's bits.
template<typename Set>
std::pair<typename Set::handle_type, bool> insert_facts(Set& bitsets, const StateLayout<GroundTag>& layout, std::span<const ygg::uint_t> values, Blocks& blocks)
{
    pack_facts(layout, values, blocks);
    return bitsets.insert_blocks(blocks);
}

template<typename Set>
std::pair<typename Set::handle_type, bool> insert_facts(Set& bitsets, const StateLayout<LiftedTag>&, const StateBits& bits, Blocks&)
{ return bitsets.insert(bits); }

/// The handle insert_facts would give, where it would store nothing.
template<typename Set>
typename Set::handle_type find_facts(const Set& bitsets, const StateLayout<GroundTag>& layout, std::span<const ygg::uint_t> values, Blocks& blocks)
{
    pack_facts(layout, values, blocks);
    return bitsets.find_blocks(blocks);
}

template<typename Set>
typename Set::handle_type find_facts(const Set& bitsets, const StateLayout<LiftedTag>&, const StateBits& bits, Blocks&)
{ return bitsets.find(bits); }

/// The facts of a built storage: a ground state's values, a lifted state's bits.
template<typename C>
std::span<const ygg::uint_t> built_facts(const urd::builder<FactStorage<GroundTag>, C>& unpacked)
{ return std::span<const ygg::uint_t>(unpacked.values); }

template<typename C>
const StateBits& built_facts(const urd::builder<FactStorage<LiftedTag>, C>& unpacked)
{ return unpacked.indices; }

template<typename C>
urd::Store<urd::sequence<ygg::uint_t>>& built_facts(urd::builder<FactStorage<GroundTag>, C>& unpacked)
{ return unpacked.values; }

template<typename C>
StateBits& built_facts(urd::builder<FactStorage<LiftedTag>, C>& unpacked)
{ return unpacked.indices; }

/// The facts of a stored record: a ground state's values, a lifted state's bits (read into `scratch`).
std::span<const ygg::uint_t> stored_facts(const urd::data<FactStorage<GroundTag>>& record, StateBits& /*scratch*/)
{ return std::span<const ygg::uint_t>(record.values.data(), record.values.size()); }

const StateBits& stored_facts(const urd::data<FactStorage<LiftedTag>>& record, StateBits& scratch)
{
    scratch.assign_words(std::span<const urd::word_t>(record.indices.words.data(), record.indices.words.size()));
    return scratch;
}
}

template<TaskKind Kind, bool ThreadSafe>
StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::StateComponentRepository(Context& ctx) : m_context(&ctx)
{
}

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    const auto [handle, inserted] = insert_facts(m_context->bitsets, m_context->layout, built_facts(unpacked), m_blocks);
    return { Key(handle), inserted };
}

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::store(const urd::data<FactStorage<Kind>>& record) -> std::pair<Handle, bool>
{ return insert_facts(m_context->bitsets, m_context->layout, stored_facts(record, m_bits), m_blocks); }

template<TaskKind Kind, bool ThreadSafe>
auto StateComponentRepository<FactStorage<Kind>, TreeBitset, ThreadSafe>::find(const urd::data<FactStorage<Kind>>& record) const -> Key
{
    auto blocks = Blocks();
    auto bits = StateBits();
    return Key(find_facts(m_context->bitsets, m_context->layout, stored_facts(record, bits), blocks));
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
    return found_key<FactStorage<Kind>>(find_facts(m_context->bitsets, m_context->layout, built_facts(unpacked), m_blocks));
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
    unpack_facts(m_context->bitsets, m_context->layout, packed, built_facts(unpacked), m_blocks);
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
