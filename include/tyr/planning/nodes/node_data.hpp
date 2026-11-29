// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_NODE_DATA_HPP_
#define TYR_PLANNING_NODES_NODE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_data.hpp"

#include <type_traits>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// A search node, packed: its state (registered: its key) and its metric (what reaching it cost, or what a search orders
/// it by). Stored in the state repository, each once (its index); a record held outside it (a search's trajectory, a
/// start node given) has none.
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::Node<Kind>>
{
    urd::key<::tyr::planning::Node<Kind>> index;
    urd::key<::tyr::planning::State<Kind>> state;
    ygg::float_t metric = 0;

    data() = default;

    data(urd::key<::tyr::planning::State<Kind>> state_, ygg::float_t metric_) : index(), state(state_), metric(metric_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"state", &data::state>, urd::field<"metric", &data::metric>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Node<Kind>> key() const noexcept { return index; }
};
}

#endif
