// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ACCUMULATORS_HPP_
#define TYR_PLANNING_ACCUMULATORS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"

#include <cstdint>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// What a plan has accumulated by a node, which a metric reads: total-cost (the actions' costs summed: their (increase
/// (total-cost) e) effects; one per transition in a task without a metric) and total-time (its makespan: the latest
/// earliest time of its happenings; 0 in a task without durative actions).
struct Accumulators
{
    ygg::float_t total_cost = 0;
    ygg::float_t total_time = 0;

    friend constexpr bool operator==(const Accumulators&, const Accumulators&) = default;

    static constexpr std::string_view name = "Accumulators";

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"total_cost", &Accumulators::total_cost>, urd::field<"total_time", &Accumulators::total_time>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};




}

#endif
