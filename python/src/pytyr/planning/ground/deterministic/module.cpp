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

#include "pytyr/planning/ground/deterministic/module.hpp"

#include "pytyr/formalism/conversions.hpp"
#include "pytyr/module.hpp"
#include "pytyr/planning/environments/deterministic/algorithms/search_result.hpp"
#include "pytyr/planning/environments/deterministic/nodes/nodes.hpp"
#include "pytyr/planning/environments/deterministic/plans/plans.hpp"
#include "pytyr/planning/environments/deterministic/successors/successors.hpp"
#include "pytyr/planning/ground/deterministic/astar_eager/module.hpp"
#include "pytyr/planning/ground/deterministic/brfs/module.hpp"
#include "pytyr/planning/ground/deterministic/gbfs_lazy/module.hpp"
#include "pytyr/planning/ground/deterministic/iw/module.hpp"
#include "pytyr/planning/ground/deterministic/siw/module.hpp"

namespace tyr::planning
{

void bind_ground_deterministic_module_definitions(nb::module_& m)
{
    // What solves a task in this environment: a plan, a start node and the labeled nodes that follow it.
    bind_labeled_nodes<GroundTag>(m);
    bind_plans<GroundTag>(m);
    bind_deterministic_environment<GroundTag>(m);
    bind_search_result<GroundTag>(m, "SearchResult");

    // A search algorithm each.
    auto astar_eager_module = m.def_submodule("astar_eager");
    astar_eager::bind_ground_module_definitions(astar_eager_module);
    auto brfs_module = m.def_submodule("brfs");
    brfs::bind_ground_module_definitions(brfs_module);
    auto gbfs_lazy_module = m.def_submodule("gbfs_lazy");
    gbfs_lazy::bind_ground_module_definitions(gbfs_lazy_module);
    auto iw_module = m.def_submodule("iw");
    iw::bind_ground_module_definitions(iw_module);
    auto siw_module = m.def_submodule("siw");
    siw::bind_ground_module_definitions(siw_module);
}

}  // namespace tyr::planning
