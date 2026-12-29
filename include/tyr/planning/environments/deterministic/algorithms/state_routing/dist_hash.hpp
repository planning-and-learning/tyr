// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_STATE_ROUTING_DIST_HASH_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_STATE_ROUTING_DIST_HASH_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/state_routing/dist_hash_concepts.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/states/unextended_state_view.hpp"

#include <boost/hash2/xxhash.hpp>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <urd/elements/content.hpp>
#include <urd/elements/hash.hpp>

namespace tyr::planning
{

/// The hash that distributes states among workers, one specialization per DistHashMode.
template<TaskKind Kind, typename HashKind>
class DistHash;

template<TaskKind Kind>
class DistHash<Kind, RandomDistHashTag>
{
public:
    explicit DistHash(uint64_t seed = 0) noexcept : m_seed(seed) {}

    void initialize(const UnextendedStateBuilderView<Kind>&) const noexcept {}

    /// By the state's content (urd::hash_content): the same state routes to the same owner from every worker.
    template<StateReadable V>
    [[nodiscard]] ygg::hash_t hash(const V& state) const
    {
        auto result = static_cast<ygg::hash_t>(m_seed);
        urd::hash_combine(result, urd::hash_content(state));
        // Final avalanche over the accumulated hash, using XXH64's 64-bit seed and result.
        return boost::hash2::xxhash_64(result).result();
    }

    template<StateReadable V>
    [[nodiscard]] urd::index<Worker> owner(const V& state, size_t num_workers) const
    {
        assert(num_workers > 0);
        // The ordinary single-worker search path pays no state-hashing cost.
        return urd::index<Worker>(static_cast<ygg::uint_t>(num_workers == 1 ? 0 : hash(state) % num_workers));
    }

private:
    uint64_t m_seed;
};

}

#endif
