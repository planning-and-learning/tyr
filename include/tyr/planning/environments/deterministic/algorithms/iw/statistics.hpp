// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_STATISTICS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_STATISTICS_HPP_

#include "tyr/declarations.hpp"

#include <fmt/base.h>
#include <optional>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::planning::iw
{

template<TaskKind Kind>
class Statistics
{
private:
    std::optional<ygg::uint_t> m_solution_arity;

public:
    void clear() noexcept { m_solution_arity = std::nullopt; }

    void set_solution_arity(ygg::uint_t arity) { m_solution_arity = arity; }

    [[nodiscard]] std::optional<ygg::uint_t> solution_arity() const { return m_solution_arity; }
};

}

template<::tyr::TaskKind Kind>
struct fmt::formatter<tyr::planning::iw::Statistics<Kind>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::planning::iw::Statistics<Kind>& value, fmt::format_context& ctx) const;
};

#endif
