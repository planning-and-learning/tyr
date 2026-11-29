// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_TAGS_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_TAGS_HPP_

#include <urd/tags.hpp>

namespace tyr::planning
{
/// Stores state components as vectors in urd pools that carry the extra urd tags `Tags`.
template<typename... Tags>
struct Vectors
{
};

/// The vectors as trees: a successor shares all but the paths to its changed values with its parent.
using TreeVector = Vectors<urd::structural_sharing>;

/// The vectors whole, in hash tables.
using Hashset = Vectors<>;

/// Like TreeVector, but stores fluent facts and derived atoms as position-stable bitset trees, inserting successors as deltas to their parent.
struct TreeBitset
{
};
}

#endif
