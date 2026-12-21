// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_STATISTICS_HPP_
#define TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_STATISTICS_HPP_

#include "planning/environments/deterministic/algorithms/search_heuristics.hpp"
#include "planning/environments/deterministic/algorithms/search_statistics.hpp"

#include <tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp>
#include <tyr/planning/environments/deterministic/algorithms/gbfs_lazy/event_handler.hpp>

namespace tyr::tests
{
namespace
{
template<TaskKind Kind>
void check_statistics(const SearchStatistics& expected, const SearchCase& test_case, const std::string& heuristic_name, CostMode cost_mode)
{
    auto context = create_search_context<Kind>(test_case.domain_file, test_case.task_file);
    // Read only for lifted tasks, whose search must not intern ground actions.
    [[maybe_unused]] const auto num_ground_actions_before = context.task->repository()->template size<formalism::ActionVariant<GroundTag>>();
    auto heuristic = create_search_heuristic<Kind>(heuristic_name, context, cost_mode);

    auto options = tyr::planning::gbfs_lazy::Options<Kind>();
    options.cost_mode = cost_mode;
    const auto result = tyr::planning::gbfs_lazy::find_solution(*context.environment, *heuristic, options);

    expect_statistics(expected, result.statistics, result);
    expect_repository_statistics(context, result.statistics);
    if constexpr (std::is_same_v<Kind, LiftedTag>)
    {
        EXPECT_EQ(context.task->repository()->template size<formalism::ActionVariant<GroundTag>>(), num_ground_actions_before);
    }
}
}

/// Checks every configuration of one fixture case.
template<TaskKind Kind>
void check_gbfs_case(const SearchCase& test_case)
{
    for (const auto& [key, expected] : test_case.configs)
    {
        SCOPED_TRACE(key);
        const auto [heuristic_name, cost_mode] = parse_costed_heuristic_key(key);
        check_statistics<Kind>(expected, test_case, heuristic_name, cost_mode);
    }
    for (const auto& [key, expected] : test_case.parallel_configs)
    {
        SCOPED_TRACE(key);
        const auto [heuristic_name, cost_mode] = parse_costed_heuristic_key(parse_parallel_key(key).first);
        auto context = create_search_context<Kind>(test_case.domain_file, test_case.task_file);
        auto heuristic = create_search_heuristic<Kind>(heuristic_name, context, cost_mode);
        auto options = tyr::planning::gbfs_lazy::Options<Kind>();
        options.cost_mode = cost_mode;
        options.num_shared_search_workers = parallel_search_workers;
        expect_parallel(expected, tyr::planning::gbfs_lazy::find_solution(*context.environment, *heuristic, options));
    }
}

}

#endif
