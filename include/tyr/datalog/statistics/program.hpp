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

#ifndef TYR_DATALOG_STATISTICS_PROGRAM_HPP_
#define TYR_DATALOG_STATISTICS_PROGRAM_HPP_

#include <chrono>
#include <yggdrasil/core/config.hpp>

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
}

#endif
