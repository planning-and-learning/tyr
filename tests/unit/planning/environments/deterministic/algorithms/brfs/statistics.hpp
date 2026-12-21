// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_BRFS_STATISTICS_HPP_
#define TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_BRFS_STATISTICS_HPP_

#include "planning/environments/deterministic/algorithms/search_statistics.hpp"

#include <tyr/planning/environments/deterministic/algorithms/brfs.hpp>
#include <tyr/planning/environments/deterministic/algorithms/brfs/event_handler.hpp>

namespace tyr::tests
{
namespace
{
template<TaskKind Kind>
void check_statistics(const SearchStatistics& expected, const SearchCase& test_case)
{
    auto context = create_search_context<Kind>(test_case.domain_file, test_case.task_file);
    auto event_handler = tyr::planning::brfs::DefaultEventHandler<Kind>::create();

    auto options = tyr::planning::brfs::Options<Kind>();
    options.event_handler = event_handler;
    const auto result = tyr::planning::brfs::find_solution(*context.environment, options);

    expect_statistics(expected, result.statistics, result);
    expect_repository_statistics(context, result.statistics);
}
}

/// Checks every configuration of one fixture case.
template<TaskKind Kind>
void check_brfs_case(const SearchCase& test_case)
{
    for (const auto& [key, expected] : test_case.configs)
    {
        SCOPED_TRACE(key);
        check_statistics<Kind>(expected, test_case);
    }
    for (const auto& [key, expected] : test_case.parallel_configs)
    {
        SCOPED_TRACE(key);
        auto context = create_search_context<Kind>(test_case.domain_file, test_case.task_file);
        auto options = tyr::planning::brfs::Options<Kind>();
        options.num_shared_search_workers = parallel_search_workers;
        expect_parallel(expected, tyr::planning::brfs::find_solution(*context.environment, options));
    }
}

}

#endif
