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

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/successors/outcome_node_data.hpp"
#include "tyr/planning/nodes/node_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// The builder of an outcome chance draws: its node, a child (interned, or built: generating a successor makes it a
/// builder of the repository's pool, its state built, registered or not), its probability and whether it fails.
template<::tyr::planning::ChanceEnvironment E, ::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::OutcomeNode<E, Kind>, C>
{
    urd::key<::tyr::planning::OutcomeNode<E, Kind>> index;
    urd::built_t<urd::index<::tyr::planning::Node<Kind>>, C> node;
    urd::built_t<ygg::float_t, C> probability;
    urd::built_t<bool, C> failed;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"node", &builder::node>, urd::field<"probability", &builder::probability>, urd::field<"failed", &builder::failed>> {}; }
};
}

#endif
