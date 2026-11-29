// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_POLICIES_AGGREGATION_HPP_
#define TYR_DATALOG_POLICIES_AGGREGATION_HPP_

#include <algorithm>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{
using Cost = ygg::float_t;

struct SumAggregation
{
    static constexpr Cost identity() noexcept { return static_cast<Cost>(0); }

    constexpr Cost operator()(Cost acc, Cost x) const noexcept { return acc + x; }
};

struct MaxAggregation
{
    static constexpr Cost identity() noexcept { return static_cast<Cost>(0); }

    constexpr Cost operator()(Cost acc, Cost x) const noexcept { return std::max(acc, x); }
};

/// The part of `total` not yet covered by `used` (saturating at zero).
inline Cost reduce_cost(Cost total, Cost used) noexcept { return used >= total ? static_cast<Cost>(0) : total - used; }

}

#endif
