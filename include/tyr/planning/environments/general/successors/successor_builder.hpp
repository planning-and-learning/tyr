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

#ifndef TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_SUCCESSOR_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_SUCCESSOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/general/successors/distribution_builder.hpp"
#include "tyr/planning/environments/general/successors/successor_data.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <vector>

namespace urd
{
/// The builder of a successor in the general environment: its label, a child (interned, or built: its binding interned,
/// or a row built: a borrowed binding copied), and its distributions, each a child (interned, or built: a builder from
/// the repository's pool); none until given. Generating a successor makes its label and distributions built (builders of
/// the repository's pools), their outcome states state builders of the node's repository, registered or not.
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::Successor<::tyr::planning::GeneralTag, Kind>, C>
{
    urd::key<::tyr::planning::Successor<::tyr::planning::GeneralTag, Kind>> index;
    urd::built_t<urd::index<::tyr::planning::Transition>, C> label;
    urd::built_t<urd::flat_vector<urd::index<::tyr::planning::Distribution<Kind>>>, C> distributions;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"label", &builder::label>, urd::field<"distributions", &builder::distributions>> {}; }
};
}

#endif
