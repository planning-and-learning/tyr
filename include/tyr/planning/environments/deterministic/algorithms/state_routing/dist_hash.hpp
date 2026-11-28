/*
 * Copyright (C) 2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_STATE_ROUTING_DIST_HASH_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_STATE_ROUTING_DIST_HASH_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/state_routing/dist_hash_concepts.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_view.hpp"

#include <boost/hash2/xxhash.hpp>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <urd/elements/content.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>

namespace tyr::planning
{

template<TaskKind Kind, typename HashKind>
class DistHash;

template<TaskKind Kind>
class DistHash<Kind, RandomDistHashTag>
{
public:
    explicit DistHash(uint64_t seed = 0) noexcept : m_seed(seed) {}

    void initialize(const StateBuilderView<Kind>&) const noexcept {}

    /// By the state's content (urd::hash_content): the same state routes to the same owner from every worker.
    template<StateReadable V>
    [[nodiscard]] ygg::hash_t hash(const V& state) const noexcept
    {
        auto result = static_cast<ygg::hash_t>(m_seed);
        urd::hash_combine(result, urd::hash_content(state));
        // Final avalanche over the accumulated hash, using XXH64's 64-bit seed and result.
        return boost::hash2::xxhash_64(result).result();
    }

    template<StateReadable V>
    [[nodiscard]] urd::index<Worker> owner(const V& state, size_t num_workers) const noexcept
    {
        assert(num_workers > 0);
        // The ordinary single-worker search path pays no state-hashing cost.
        return urd::index<Worker>(static_cast<ygg::uint_t>(num_workers == 1 ? 0 : hash(state) % num_workers));
    }

private:
    uint64_t m_seed;
};

template<TaskKind Kind>
class DistHash<Kind, LMCutDistHashTag>
{
public:
    explicit DistHash(uint64_t seed = 0) noexcept : m_fallback(seed), m_seed(seed) {}

    /// Select the initial state's unit-cost LM-cut frontier and positive task goals once before routing.
    void initialize(const StateBuilderView<Kind>& start_state);

    /// Instantiated in the source for StateBuilderView and StateBuilderView.
    template<StateReadable V>
    [[nodiscard]] ygg::hash_t hash(const V& state) const noexcept;

    template<StateReadable V>
    [[nodiscard]] urd::index<Worker> owner(const V& state, size_t num_workers) const noexcept
    {
        assert(num_workers > 0);
        return urd::index<Worker>(static_cast<ygg::uint_t>(num_workers == 1 ? 0 : hash(state) % num_workers));
    }

private:
    struct Feature
    {
        urd::index<formalism::Atom<GroundTag, formalism::FluentTag>> atom;
        urd::data<formalism::FDRFact<formalism::FluentTag>> fact;
    };

    DistHash<Kind, RandomDistHashTag> m_fallback;
    uint64_t m_seed;
    urd::Store<urd::sequence<Feature>> m_features;
    bool m_initialized { false };
};

extern template class DistHash<GroundTag, LMCutDistHashTag>;
extern template class DistHash<LiftedTag, LMCutDistHashTag>;

}

#endif
