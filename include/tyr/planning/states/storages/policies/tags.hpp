// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_TAGS_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_TAGS_HPP_

#include <concepts>
#include <type_traits>
#include <urd/tags.hpp>

namespace tyr::planning
{
/// A state's fluent facts and derived atoms as sequences of blocks of bits: a ground state's packed values, a lifted
/// state's bitsets. An atom's bits never move.
struct Dense
{
};

/// A lifted state's fluent facts and derived atoms as the sequences of their true positions.
struct Sparse
{
};

/// Stores state components as sequences, facts and atoms in `Encoding` (Dense, Sparse), in urd pools that carry the extra
/// urd tags `Tags`: urd::structural_sharing stores them as trees, so that a successor shares all but the paths to its
/// changed values with its parent (urd::tree_arity<N>: of N children per node); none stores them whole, in
/// hash tables.
template<typename Encoding, typename... Tags>
struct Vectors
{
};

/// The tag a pool of Dense blocks carries for a policy's `Tag`: with structural sharing, all-zero subtrees take nothing,
/// as bitsets are long and mostly zero.
template<typename Tag>
using BlocksTag = std::conditional_t<std::same_as<Tag, urd::structural_sharing>, urd::zero_subtrees, Tag>;
}

#endif
