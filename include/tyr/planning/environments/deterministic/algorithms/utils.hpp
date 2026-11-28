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

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_UTILS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_UTILS_HPP_

#include "tyr/planning/environments/deterministic/algorithms/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

inline ygg::float_t compute_successor_g_value(ygg::float_t source_g_value, ygg::float_t generated_successor_g_value, CostMode mode)
{
    switch (mode)
    {
        case CostMode::UNIT:
            return ygg::FloatTolerance<ygg::float_t>::canonicalize(source_g_value + 1);
        case CostMode::GENERAL:
            return ygg::FloatTolerance<ygg::float_t>::canonicalize(generated_successor_g_value);
    }

    throw std::runtime_error("compute_successor_g_value(...): unknown action cost mode.");
}

/// The start node of a search in `state_repository`: the task's initial node, or `start_node` (a packed node of the task,
/// of any repository) unpacked there (its state registered there).
template<TaskKind Kind>
NodeBuilder<Kind> normalize_start_node(Task<Kind>& task,
                                       StateRepository<Kind>& state_repository,
                                       AxiomEvaluator<Kind>& axiom_evaluator,
                                       const std::optional<OwnedNodeRecordView<Kind>>& start_node);

extern template NodeBuilder<GroundTag> normalize_start_node(Task<GroundTag>& task,
                                                            StateRepository<GroundTag>& state_repository,
                                                            AxiomEvaluator<GroundTag>& axiom_evaluator,
                                                            const std::optional<OwnedNodeRecordView<GroundTag>>& start_node);
extern template NodeBuilder<LiftedTag> normalize_start_node(Task<LiftedTag>& task,
                                                            StateRepository<LiftedTag>& state_repository,
                                                            AxiomEvaluator<LiftedTag>& axiom_evaluator,
                                                            const std::optional<OwnedNodeRecordView<LiftedTag>>& start_node);

template<TaskKind Kind>
struct SearchResult
{
    SearchStatus status = SearchStatus::IN_PROGRESS;
    std::optional<OwnedPlanBuilderView<DeterministicTag, Kind>> plan = std::nullopt;
    std::optional<OwnedNodeRecordView<Kind>> goal_node = std::nullopt;
    std::optional<std::pair<size_t, size_t>> cycle_range = std::nullopt;
    /// Idle time is summed worker time and may exceed the aggregate wall time.
    Statistics statistics {};
    /// Ordered by worker index. Shared task-repository memory is reported only by statistics.
    urd::Store<urd::sequence<Statistics>> worker_statistics;

    /// Fraction of aggregate search-worker capacity not spent waiting for work.
    [[nodiscard]] ygg::float_t get_worker_utilization() const noexcept
    {
        const auto search_time = std::chrono::duration<long double>(statistics.get_search_time()).count();
        const auto capacity = search_time * worker_statistics.size();
        if (capacity <= 0)
            return 0;

        const auto idle_time = std::chrono::duration<long double>(statistics.get_idle_time()).count();
        constexpr auto full_utilization = 1.0L;
        return static_cast<ygg::float_t>(std::clamp(full_utilization - idle_time / capacity, 0.0L, full_utilization));
    }
};

}

#endif
