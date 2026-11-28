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

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_SUCCESSORS_CHECK_REPOSITORY_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_SUCCESSORS_CHECK_REPOSITORY_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"

#include <stdexcept>

namespace tyr::planning
{

/// Throws unless `node` reads through `repository`: a successor's states are builders of its node's repository.
template<TaskKind Kind>
void check_repository(const StateRepository<Kind>& repository, const NodeBuilderView<Kind>& node)
{
    if (&node.context() != &repository)
        throw std::invalid_argument("successors: the node belongs to a different state repository.");
}

}

#endif
