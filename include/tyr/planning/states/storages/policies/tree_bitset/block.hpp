// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_TREE_BITSET_BLOCK_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_TREE_BITSET_BLOCK_HPP_

#include <cstddef>
#include <limits>
#include <urd/repr/pools/tree_bitset.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning::tree_bitset
{
/// Blocks have the width of a tree child slot, so TreeBitsetSet stores them inline without a leaf table.
using Block = ygg::uint_t;
using Flip = urd::block_flip;

inline constexpr size_t bits_per_block = std::numeric_limits<Block>::digits;
}

#endif
