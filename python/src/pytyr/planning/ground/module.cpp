// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/ground/module.hpp"

#include "pytyr/planning/ground/deterministic/module.hpp"
#include "pytyr/planning/ground/general/module.hpp"
#include "pytyr/planning/ground/nondeterministic/module.hpp"
#include "pytyr/planning/ground/probabilistic/module.hpp"
#include "pytyr/planning/planning.hpp"
#include "pytyr/planning/programs/programs.hpp"
#include "pytyr/planning/successors/ground/match_tree.hpp"
#include "pytyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/states/state_repository.hpp"

namespace tyr::planning
{

void bind_ground_module_definitions(nb::module_& m)
{
    bind_ground_task(m);

    bind_programs<GroundTag>(m);

    bind_kind_definitions<GroundTag>(m);
    bind_match_tree(m);

    // An environment each: what nature does once a transition is chosen.
    auto deterministic = m.def_submodule("deterministic", "One successor state per transition.");
    bind_ground_deterministic_module_definitions(deterministic);
    auto nondeterministic = m.def_submodule("nondeterministic", "An adversary picks one of a transition's outcomes (oneof).");
    bind_ground_nondeterministic_module_definitions(nondeterministic);
    auto probabilistic = m.def_submodule("probabilistic", "Chance draws one of a transition's outcomes (probabilistic).");
    bind_ground_probabilistic_module_definitions(probabilistic);
    auto general = m.def_submodule("general", "An adversary picks a distribution, chance draws an outcome from it.");
    bind_ground_general_module_definitions(general);
}

}  // namespace tyr::planning
