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
#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_DATA_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_data.hpp"
#include "tyr/planning/nodes/node_data.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{
/// A plan, packed: its start node and the labeled nodes that follow it, each stored in the state repository (their
/// indices). Stored there too, each once (its index).
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>>
{
    urd::key<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>> index;
    urd::index<::tyr::planning::Node<Kind>> start_node;
    urd::flat_vector<urd::index<::tyr::planning::LabeledNode<Kind>>> labeled_succ_nodes;

    data() = default;

    data(urd::index<::tyr::planning::Node<Kind>> start_node_, urd::flat_vector<urd::index<::tyr::planning::LabeledNode<Kind>>> labeled_succ_nodes_) :
        index(),
        start_node(start_node_),
        labeled_succ_nodes(std::move(labeled_succ_nodes_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"start_node", &data::start_node>, urd::field<"labeled_succ_nodes", &data::labeled_succ_nodes>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>> key() const noexcept { return index; }
};
}

#endif
