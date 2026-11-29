// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SIW_STATISTICS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SIW_STATISTICS_HPP_

#include "tyr/declarations.hpp"

#include <algorithm>
#include <fmt/base.h>
#include <optional>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::planning::siw
{

template<TaskKind Kind>
class Statistics
{
private:
    std::optional<ygg::uint_t> m_maximum_effective_width;
    double m_total_effective_width = 0.;
    ygg::uint_t m_num_solved_subsearches = 0;

public:
    void clear() noexcept
    {
        m_maximum_effective_width = std::nullopt;
        m_total_effective_width = 0.;
        m_num_solved_subsearches = 0;
    }

    void add_effective_width(ygg::uint_t width)
    {
        m_maximum_effective_width = m_maximum_effective_width ? std::max(*m_maximum_effective_width, width) : width;
        m_total_effective_width += static_cast<double>(width);
        ++m_num_solved_subsearches;
    }

    [[nodiscard]] std::optional<ygg::uint_t> maximum_effective_width() const { return m_maximum_effective_width; }

    [[nodiscard]] std::optional<double> average_effective_width() const
    {
        if (m_num_solved_subsearches == 0)
            return std::nullopt;
        return m_total_effective_width / static_cast<double>(m_num_solved_subsearches);
    }

    [[nodiscard]] ygg::uint_t num_solved_subsearches() const { return m_num_solved_subsearches; }
};

}  // namespace tyr::planning::siw

template<::tyr::TaskKind Kind>
struct fmt::formatter<tyr::planning::siw::Statistics<Kind>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::planning::siw::Statistics<Kind>& value, fmt::format_context& ctx) const;
};

#endif
