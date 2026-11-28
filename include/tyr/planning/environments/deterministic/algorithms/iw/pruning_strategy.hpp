/*
 * Copyright (C) 2025-2026 Dominik Drexler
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

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_PRUNING_STRATEGY_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_PRUNING_STRATEGY_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/novelty_table.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/utils.hpp"
#include "tyr/planning/strategies/pruning.hpp"

#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <urd/config.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning::iw
{

template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class NoveltyPruningStrategy : public PruningStrategy<Kind, V>
{
public:
    explicit NoveltyPruningStrategy(ygg::uint_t max_arity) : m_max_arity(max_arity), m_root_state(std::make_shared<SharedRootState>())
    {
        if (max_arity > MaxArity)
            throw std::invalid_argument("NoveltyPruningStrategy(...): max_arity exceeds iw::MaxArity.");
    }

    static std::shared_ptr<NoveltyPruningStrategy<Kind, V>> create(ygg::uint_t max_arity)
    { return std::make_shared<NoveltyPruningStrategy<Kind, V>>(max_arity); }

    [[nodiscard]] PruningStrategyPtr<Kind, V> make_worker(urd::index<Worker>) const override
    {
        m_root_state->enable_thread_safety();
        return std::shared_ptr<NoveltyPruningStrategy>(new NoveltyPruningStrategy(m_max_arity, m_root_state, m_novelty_table.make_worker()));
    }

    bool should_prune_state(const V& state) override
    {
        if (m_max_arity == 0)
            return !m_root_state->initialize_or_matches(state);

        return !m_novelty_table.insert(state, m_max_arity);
    }

    bool should_prune_successor_state(const V& state, const V& succ_state, bool is_new_succ) override
    {
        if (m_max_arity == 0)
        {
            static_cast<void>(succ_state);
            if (!is_new_succ)
                return false;

            return !m_root_state->matches(state);
        }

        return is_new_succ && !m_novelty_table.insert(state, succ_state, m_max_arity);
    }

private:
    struct SharedRootState
    {
        bool initialize_or_matches(const V& state)
        {
            const auto lock = lock_if_shared();
            if (!identity)
                identity = state.pack();
            return matches_unlocked(state);
        }

        bool matches(const V& state) const
        {
            const auto lock = lock_if_shared();
            return identity && matches_unlocked(state);
        }

        /// Worker construction happens before search threads start.
        void enable_thread_safety() const noexcept { thread_safe = true; }

    private:
        std::unique_lock<std::mutex> lock_if_shared() const
        {
            auto lock = std::unique_lock(mutex, std::defer_lock);
            if (thread_safe)
                lock.lock();
            return lock;
        }

        bool matches_unlocked(const V& state) const
        {
            URD_ASSUME(identity.has_value());
            return *identity == state.pack();
        }

        // Justification: protects the one-time state-identity publication and subsequent reads shared by arity-zero workers; without it, workers could
        // initialize different roots or race while observing the root identity.
        mutable std::mutex mutex;
        mutable bool thread_safe { false };
        std::optional<StateView<Kind>> identity;
    };

    NoveltyPruningStrategy(ygg::uint_t max_arity, std::shared_ptr<SharedRootState> root_state, DynamicNoveltyTable<MaxArity> novelty_table) :
        m_max_arity(max_arity),
        m_root_state(std::move(root_state)),
        m_novelty_table(std::move(novelty_table))
    {
    }

    ygg::uint_t m_max_arity;
    std::shared_ptr<SharedRootState> m_root_state;
    DynamicNoveltyTable<MaxArity> m_novelty_table;
};

}

#endif
