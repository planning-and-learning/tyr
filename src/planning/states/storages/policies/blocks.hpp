// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_BLOCKS_HPP_
#define TYR_SRC_PLANNING_BLOCKS_HPP_

// Blocks and block flips of packed state rows (packed ground values, bitsets), for the state storages.

#include "tyr/planning/states/storages/policies/block.hpp"
#include "tyr/planning/states/storages/policies/scratch.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <urd/bits.hpp>
#include <urd/config.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{
/// Sorts `flips` by position and combines flips of the same block, dropping flips that cancel out and those
/// past the first `size` blocks, which a row of that size is cut before: what inserting flips requires.
inline void normalize_flips(urd::Sequence<urd::block_flip>& flips, std::size_t size)
{
    std::ranges::sort(flips, {}, &urd::block_flip::position);
    auto last = std::size_t { 0 };
    for (std::size_t i = 0; i < flips.size(); ++i)
    {
        if (last > 0 && flips[last - 1].position == flips[i].position)
            flips[last - 1].mask ^= flips[i].mask;
        else
            flips[last++] = flips[i];
    }
    flips.resize(last);
    erase_if(flips, [size](const urd::block_flip& flip) { return flip.mask == 0 || flip.position >= size; });
}

/// Appends the flips that XOR the `length`-bit integer `value` into the bits starting at bit `offset` of block
/// `position`, as used for bit-packed integers. The integer may span two blocks.
inline void append_int_flips(std::uint32_t position, std::uint8_t offset, std::uint8_t length, Block value, urd::Sequence<urd::block_flip>& flips)
{
    auto masks = std::array<Block, 2> {};
    urd::bits::write_int<Block>(masks, value, offset, length);
    for (std::uint32_t i = 0; i < masks.size(); ++i)
        if (masks[i] != Block { 0 })
            flips.push_back(urd::block_flip { position + i, masks[i] });
}

/// Block `i` of a dense set's words (StateBits::significant_words), 0 past them: the low (even i) or high (odd i) half
/// of word i / 2.
inline Block block_of(std::span<const urd::word_t> words, std::size_t i) noexcept
{
    if (i / 2 >= words.size())
        return 0;
    return static_cast<Block>(
        urd::bits::read_int<urd::word_t>(words.subspan(i / 2), bits_per_block * (i % 2), bits_per_block));
}

/// The number of blocks of bits given by their words, up to the last nonzero one.
inline std::size_t num_blocks(std::span<const urd::word_t> words)
{
    auto result = 2 * words.size();
    while (result > 0 && block_of(words, result - 1) == 0)
        --result;
    return result;
}

/// Sets `bits` to those of `blocks`: block_of's inverse.
template<typename Bits>
void assign_blocks(Bits& bits, std::span<const Block> blocks)
{
    bits.assign_words((blocks.size() + 1) / 2,
                      [blocks](std::span<urd::word_t> words)
                      {
                          for (std::size_t i = 0; i < blocks.size(); ++i)
                              urd::bits::write_int<urd::word_t>(
                                  words.subspan(i / 2), blocks[i], bits_per_block * (i % 2), bits_per_block);
                      });
}

/// Appends the flips that turn the first `size` blocks of the bits `from` into those of `to`, both given by their words.
inline void append_flips(std::span<const urd::word_t> from, std::span<const urd::word_t> to, std::size_t size, urd::Sequence<urd::block_flip>& flips)
{
    for (std::size_t i = 0; i < size; ++i)
        if (const auto mask = block_of(from, i) ^ block_of(to, i); mask != 0)
            flips.push_back(urd::block_flip { static_cast<std::uint32_t>(i), mask });
}

/// Whether a pool holds its rows whole, to read in place; one with structural sharing holds them as trees.
template<typename Pool>
concept HoldsWholeRows = requires(const Pool& pool, typename Pool::handle_type handle) { pool.at(handle); };

/// The row `base` cut or, with zeros, extended to `size` blocks, and then with the scratch's flips applied, into the
/// scratch's row: how a pool of whole rows takes a successor.
template<typename Pool>
std::span<const Block> flipped_row(const Pool& pool, typename Pool::handle_type base, std::size_t size, StorageScratch& scratch)
{
    const auto parent = pool.at(base);
    scratch.row.assign(parent.data(), parent.data() + std::min<std::size_t>(parent.size(), size));
    scratch.row.resize(size);
    for (const auto& flip : scratch.flips)
        scratch.row[flip.position] ^= flip.mask;
    return scratch.row;
}

/// Inserts the row `base` cut or, with zeros, extended to `size` blocks, with the scratch's flips applied (sorted by
/// unique position below `size`). A pool of trees rebuilds only the paths to them.
template<typename Pool>
auto insert_flips(Pool& pool, typename Pool::handle_type base, std::size_t size, StorageScratch& scratch)
{
    if constexpr (HoldsWholeRows<Pool>)
        return pool.insert(flipped_row(pool, base, size, scratch));
    else
        return pool.insert_flips(base, scratch.flips, size);
}

/// The handle insert_flips would give, where it would store nothing.
template<typename Pool>
auto find_flips(const Pool& pool, typename Pool::handle_type base, std::size_t size, StorageScratch& scratch)
{
    if constexpr (HoldsWholeRows<Pool>)
        return pool.find(flipped_row(pool, base, size, scratch));
    else
        return pool.find_flips(base, scratch.flips, size);
}

/// The `num_blocks` blocks of the stored row `handle`: in place, or read into `buffer` from a tree, zeros after its row.
template<typename Pool>
std::span<const Block> stored_blocks(const Pool& pool, typename Pool::handle_type handle, std::size_t num_blocks, urd::Sequence<Block>& buffer)
{
    if constexpr (HoldsWholeRows<Pool>)
    {
        const auto view = pool.at(handle);
        return std::span(view.data(), view.size());
    }
    else
    {
        buffer.assign(num_blocks, Block { 0 });
        pool.copy(handle, std::span(buffer).first(pool.row_size(handle)));
        return std::span<const Block>(buffer);
    }
}

}

#endif
