// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_STATISTICS_RULE_HPP_
#define TYR_DATALOG_STATISTICS_RULE_HPP_

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fmt/base.h>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::datalog
{

struct RuleStatistics
{
    uint64_t num_executions { 0 };
    std::chrono::nanoseconds initialize_time { 0 };
    std::chrono::nanoseconds process_generate_time { 0 };
    std::chrono::nanoseconds total_time { 0 };

    RuleStatistics& operator+=(const RuleStatistics& other) noexcept
    {
        num_executions += other.num_executions;
        initialize_time += other.initialize_time;
        process_generate_time += other.process_generate_time;
        total_time += other.total_time;
        return *this;
    }
};

struct RuleWorkerStatistics
{
    uint64_t num_executions { 0 };
    uint64_t num_generated_rules { 0 };
    uint64_t num_rejected_rules { 0 };

    RuleWorkerStatistics& operator+=(const RuleWorkerStatistics& other) noexcept
    {
        num_executions += other.num_executions;
        num_generated_rules += other.num_generated_rules;
        num_rejected_rules += other.num_rejected_rules;
        return *this;
    }
};

struct AggregatedRuleStatistics
{
    uint64_t num_executions { 0 };
    std::chrono::nanoseconds initialize_time { 0 };
    std::chrono::nanoseconds process_generate_time { 0 };
    std::chrono::nanoseconds total_time { 0 };

    size_t sample_count { 0 };
    std::chrono::nanoseconds tot_time_min { 0 };
    std::chrono::nanoseconds tot_time_max { 0 };
    std::chrono::nanoseconds tot_time_median { 0 };
    std::chrono::nanoseconds avg_time_min { 0 };
    std::chrono::nanoseconds avg_time_max { 0 };
    std::chrono::nanoseconds avg_time_median { 0 };
};

struct AggregatedRuleWorkerStatistics
{
    uint64_t num_executions { 0 };
    uint64_t num_generated_rules { 0 };
    uint64_t num_rejected_rules { 0 };
};

/// The median of nonempty samples (the mean of the middle two for an even count); reorders them.
inline std::chrono::nanoseconds median(urd::Store<urd::sequence<std::chrono::nanoseconds>>& samples)
{
    const auto middle = samples.begin() + static_cast<std::ptrdiff_t>(samples.size() / 2);
    std::nth_element(samples.begin(), middle, samples.end());
    if (samples.size() % 2 == 1)
        return *middle;
    return (*std::max_element(samples.begin(), middle) + *middle) / 2;
}

inline AggregatedRuleStatistics compute_aggregated_rule_statistics(const urd::Store<urd::sequence<datalog::RuleStatistics>>& statistics)
{
    AggregatedRuleStatistics result {};

    urd::Store<urd::sequence<std::chrono::nanoseconds>> samples;
    samples.reserve(statistics.size());
    urd::Store<urd::sequence<std::chrono::nanoseconds>> avg_samples;
    avg_samples.reserve(statistics.size());

    for (const auto& rs : statistics)
    {
        if (rs.num_executions == 0)
            continue;

        samples.push_back(rs.total_time);
        avg_samples.emplace_back(rs.total_time / rs.num_executions);
        result.num_executions += rs.num_executions;
        result.total_time += rs.total_time;
        result.initialize_time += rs.initialize_time;
        result.process_generate_time += rs.process_generate_time;
    }

    result.sample_count = samples.size();
    if (samples.empty())
        return result;

    const auto [tot_min, tot_max] = std::minmax_element(samples.begin(), samples.end());
    result.tot_time_min = *tot_min;
    result.tot_time_max = *tot_max;
    const auto [avg_min, avg_max] = std::minmax_element(avg_samples.begin(), avg_samples.end());
    result.avg_time_min = *avg_min;
    result.avg_time_max = *avg_max;
    result.tot_time_median = median(samples);
    result.avg_time_median = median(avg_samples);

    return result;
}

inline AggregatedRuleWorkerStatistics compute_aggregated_rule_worker_statistics(const urd::Store<urd::sequence<RuleWorkerStatistics>>& statistics)
{
    auto result = AggregatedRuleWorkerStatistics {};

    for (const auto& rs : statistics)
    {
        result.num_executions += rs.num_executions;
        result.num_generated_rules += rs.num_generated_rules;
        result.num_rejected_rules += rs.num_rejected_rules;
    }

    return result;
}

}

template<>
struct fmt::formatter<tyr::datalog::RuleStatistics, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::datalog::RuleStatistics& value, fmt::format_context& ctx) const;
};

template<>
struct fmt::formatter<tyr::datalog::AggregatedRuleStatistics, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::datalog::AggregatedRuleStatistics& value, fmt::format_context& ctx) const;
};

template<>
struct fmt::formatter<tyr::datalog::RuleWorkerStatistics, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::datalog::RuleWorkerStatistics& value, fmt::format_context& ctx) const;
};

template<>
struct fmt::formatter<tyr::datalog::AggregatedRuleWorkerStatistics, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::datalog::AggregatedRuleWorkerStatistics& value, fmt::format_context& ctx) const;
};

#endif
