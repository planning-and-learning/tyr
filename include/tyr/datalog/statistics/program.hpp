// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_STATISTICS_PROGRAM_HPP_
#define TYR_DATALOG_STATISTICS_PROGRAM_HPP_

#include "tyr/datalog/statistics/rule.hpp"

#include <chrono>
#include <fmt/base.h>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::datalog
{
struct ProgramStatistics
{
    ygg::uint_t num_executions { 0 };
    std::chrono::nanoseconds parallel_time { 0 };
    std::chrono::nanoseconds total_time { 0 };

    ProgramStatistics& operator+=(const ProgramStatistics& other) noexcept
    {
        num_executions += other.num_executions;
        parallel_time += other.parallel_time;
        total_time += other.total_time;
        return *this;
    }
};

/// What the evaluations of a lifted program kept: its own statistics, its rules' and their workers', aggregated.
struct ProgramSummary
{
    ProgramStatistics program;
    AggregatedRuleStatistics rules;
    AggregatedRuleWorkerStatistics rule_workers;
};
}

template<>
struct fmt::formatter<tyr::datalog::ProgramStatistics, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::datalog::ProgramStatistics& value, fmt::format_context& ctx) const;
};

template<>
struct fmt::formatter<tyr::datalog::ProgramSummary, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::datalog::ProgramSummary& value, fmt::format_context& ctx) const;
};

#endif
