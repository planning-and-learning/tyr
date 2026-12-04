// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/ground/deterministic/module.hpp"

#include "pytyr/formalism/conversions.hpp"
#include "pytyr/module.hpp"
#include "pytyr/planning/environments/deterministic/algorithms/search_result.hpp"
#include "pytyr/planning/environments/deterministic/plans/plans.hpp"
#include "pytyr/planning/environments/deterministic/successors/successors.hpp"
#include "pytyr/planning/environments/successors/successors.hpp"
#include "pytyr/planning/ground/deterministic/astar_eager/module.hpp"
#include "pytyr/planning/ground/deterministic/brfs/module.hpp"
#include "pytyr/planning/ground/deterministic/gbfs_lazy/module.hpp"
#include "pytyr/planning/ground/deterministic/iw/module.hpp"
#include "pytyr/planning/ground/deterministic/siw/module.hpp"

namespace tyr::planning
{

void bind_ground_deterministic_module_definitions(nb::module_& m)
{
    // What solves a task in this environment: a plan, a start node and the successors that follow it.
    bind_deterministic_successors<GroundTag>(m);
    bind_plans<GroundTag>(m);
    bind_deterministic_environment<GroundTag>(m);
    bind_search_result<GroundTag>(m, "SearchResult");

    // A search algorithm each.
    auto astar_eager_module = m.def_submodule("astar_eager", "Eager A* search on ground tasks.");
    astar_eager::bind_ground_module_definitions(astar_eager_module);
    auto brfs_module = m.def_submodule("brfs", "Breadth-first search on ground tasks.");
    brfs::bind_ground_module_definitions(brfs_module);
    auto gbfs_lazy_module = m.def_submodule("gbfs_lazy", "Lazy greedy best-first search on ground tasks.");
    gbfs_lazy::bind_ground_module_definitions(gbfs_lazy_module);
    auto iw_module = m.def_submodule("iw", "Iterated width search (IW) on ground tasks.");
    iw::bind_ground_module_definitions(iw_module);
    auto siw_module = m.def_submodule("siw", "Serialized iterated width search (SIW) on ground tasks.");
    siw::bind_ground_module_definitions(siw_module);
}

}  // namespace tyr::planning
