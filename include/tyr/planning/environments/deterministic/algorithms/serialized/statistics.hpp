// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SERIALIZED_STATISTICS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SERIALIZED_STATISTICS_HPP_

#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"

#include <concepts>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning::serialized
{

template<std::copy_constructible Stats = tyr::planning::Statistics>
class Statistics
{
    using SearchStatistics = tyr::planning::Statistics;
    using SolverStatistics = Stats;

private:
    urd::Sequence<SearchStatistics> m_search_statistics;
    urd::Sequence<SolverStatistics> m_solver_statistics;

public:
    void clear()
    {
        m_search_statistics.clear();
        m_solver_statistics.clear();
    }

    void add_search_statistics(const SearchStatistics& statistics) { m_search_statistics.push_back(statistics); }

    void add_solver_statistics(const SolverStatistics& statistics) { m_solver_statistics.push_back(statistics); }

    [[nodiscard]] ygg::uint_t num_subsearches() const { return static_cast<ygg::uint_t>(m_search_statistics.size()); }

    [[nodiscard]] const urd::Sequence<SearchStatistics>& search_statistics() const { return m_search_statistics; }

    [[nodiscard]] const urd::Sequence<SolverStatistics>& solver_statistics() const { return m_solver_statistics; }
};

}  // namespace tyr::planning::serialized

#endif
