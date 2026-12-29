// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_UTILS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_UTILS_HPP_

#include "tyr/planning/environments/deterministic/algorithms/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <optional>
#include <stdexcept>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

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
        case CostMode::GENERAL_PLUS_ONE:
            break;
    }

    throw std::runtime_error("compute_successor_g_value(...): unknown action cost mode.");
}

/// The start node of a search in `environment`'s state repository: the task's initial node, or `start_node` (a node of
/// the task kept by its state's key, of any repository) moved there (its state registered there).
template<TaskKind Kind>
UnextendedNodeBuilder<Kind> normalize_start_node(const Environment<DeterministicTag, Kind>& environment,
                                                 const std::optional<OwnedUnextendedNodeBuilderView<Kind>>& start_node);

extern template UnextendedNodeBuilder<GroundTag> normalize_start_node(const Environment<DeterministicTag, GroundTag>& environment,
                                                                      const std::optional<OwnedUnextendedNodeBuilderView<GroundTag>>& start_node);
extern template UnextendedNodeBuilder<LiftedTag> normalize_start_node(const Environment<DeterministicTag, LiftedTag>& environment,
                                                                      const std::optional<OwnedUnextendedNodeBuilderView<LiftedTag>>& start_node);

template<TaskKind Kind>
struct SearchResult
{
    SearchStatus status = SearchStatus::IN_PROGRESS;
    std::optional<OwnedPlanBuilderView<DeterministicTag, Kind>> plan = std::nullopt;
    std::optional<std::pair<size_t, size_t>> cycle_range = std::nullopt;
    /// Idle time is summed worker time and may exceed the aggregate wall time.
    Statistics statistics {};
    /// Ordered by worker index. Shared task-repository memory is reported only by statistics.
    urd::Sequence<Statistics> worker_statistics;

    /// Fraction of aggregate search-worker capacity not spent waiting for work.
    [[nodiscard]] ygg::float_t worker_utilization() const noexcept
    {
        const auto search_time = std::chrono::duration<long double>(statistics.search_time()).count();
        const auto capacity = search_time * worker_statistics.size();
        if (capacity <= 0)
            return 0;

        const auto idle_time = std::chrono::duration<long double>(statistics.idle_time()).count();
        constexpr auto full_utilization = 1.0L;
        return static_cast<ygg::float_t>(std::clamp(full_utilization - idle_time / capacity, 0.0L, full_utilization));
    }
};

}

/// Its status and, where it has a plan, the plan's length and cost.
template<::tyr::TaskKind Kind>
struct fmt::formatter<tyr::planning::SearchResult<Kind>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::planning::SearchResult<Kind>& value, fmt::format_context& ctx) const;
};

#endif
