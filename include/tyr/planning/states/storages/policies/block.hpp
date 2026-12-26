// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_BLOCK_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_BLOCK_HPP_

#include <cstddef>
#include <limits>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
/// A part of a state's bits (packed ground values, bitsets), of the width of a tree's child slot, so urd's trees store
/// it inline, without a leaf table.
using Block = ygg::uint_t;

inline constexpr std::size_t bits_per_block = std::numeric_limits<Block>::digits;
}

#endif
