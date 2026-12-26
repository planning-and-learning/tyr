// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_SCRATCH_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_SCRATCH_HPP_

#include "tyr/planning/states/storages/policies/block.hpp"

#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// The buffers a worker's pools of state storages work in, so that inserts and lookups allocate nothing once these have
/// grown. A worker (StateRepository) owns one, which its pools share: none keeps anything there between two calls.
struct StorageScratch
{
    /// A row as its pool stores it, and its parent's.
    urd::Sequence<ygg::uint_t> row;
    urd::Sequence<ygg::uint_t> parent_row;
    /// The changes of a successor's row to its parent's.
    urd::Sequence<urd::block_flip> flips;
    urd::Sequence<urd::Write<ygg::uint_t>> writes;
    urd::Sequence<urd::Write<ygg::float_t>> float_writes;
};

}

#endif
