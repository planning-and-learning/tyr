// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_NODE_DATA_HPP_
#define TYR_PLANNING_NODES_NODE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_data.hpp"

#include <type_traits>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// A search node, packed: its state (registered: its key), its metric (the task's metric's value at it, or what a search
/// orders it by), the accumulators the metric reads (Accumulators: total-cost and total-time so far; total-cost the part
/// accumulated as numbers: the part that depends on durations not fixed yet is its state's, total_cost_expression), and
/// whether its metric is a number (false where it depends on a duration not fixed yet: `metric` is 0 then, and the node's
/// metric_expression gives it). Stored in the state repository, each once (its index); a record held outside it (a
/// search's trajectory, a start node given) has none.
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::Node<Kind>>
{
    urd::key<::tyr::planning::Node<Kind>> index;
    urd::key<::tyr::planning::State<Kind>> state;
    ygg::float_t metric = 0;
    ygg::float_t total_cost = 0;
    ygg::float_t total_time = 0;
    bool metric_fixed = true;

    data() = default;

    data(urd::key<::tyr::planning::State<Kind>> state_, ygg::float_t metric_) : index(), state(state_), metric(metric_) {}

    data(urd::key<::tyr::planning::State<Kind>> state_, ygg::float_t metric_, ygg::float_t total_cost_, ygg::float_t total_time_) :
        index(),
        state(state_),
        metric(metric_),
        total_cost(total_cost_),
        total_time(total_time_)
    {
    }

    data(urd::key<::tyr::planning::State<Kind>> state_, ygg::float_t metric_, ygg::float_t total_cost_, ygg::float_t total_time_, bool metric_fixed_) :
        index(),
        state(state_),
        metric(metric_),
        total_cost(total_cost_),
        total_time(total_time_),
        metric_fixed(metric_fixed_)
    {
    }

    data(urd::key<::tyr::planning::State<Kind>> state_, ygg::float_t metric_, ::tyr::planning::Accumulators accumulators) :
        index(),
        state(state_),
        metric(metric_),
        total_cost(accumulators.total_cost),
        total_time(accumulators.total_time)
    {
    }

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"state", &data::state>,
                           urd::field<"metric", &data::metric>,
                           urd::field<"total_cost", &data::total_cost>,
                           urd::field<"total_time", &data::total_time>,
                           urd::field<"metric_fixed", &data::metric_fixed>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Node<Kind>> key() const noexcept { return index; }
};
}

#endif
