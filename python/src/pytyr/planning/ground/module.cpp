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
    auto deterministic = m.def_submodule("deterministic",
                                         "The deterministic environment on ground tasks.\n\nOne successor state per transition: what nature does not touch. "
                                         "Its plans are sequences of successors, and its\nsubmodules are the search algorithms.");
    bind_ground_deterministic_module_definitions(deterministic);
    auto nondeterministic =
        m.def_submodule("nondeterministic",
                        "The nondeterministic environment on ground tasks.\n\nA transition has several outcomes, all listed, without probabilities (oneof).");
    bind_ground_nondeterministic_module_definitions(nondeterministic);
    auto probabilistic = m.def_submodule("probabilistic",
                                         "The probabilistic environment on ground tasks.\n\nAll of a transition's outcomes listed, each with its probability "
                                         "(probabilistic effects): their probabilities sum to 1.");
    bind_ground_probabilistic_module_definitions(probabilistic);
    auto general =
        m.def_submodule("general",
                        "The general environment on ground tasks.\n\nAll of a transition's distributions over outcomes listed, each with all its outcomes and "
                        "their probabilities (oneof\nand probabilistic effects, in any nesting).\nEach successor is of the kind its shape is: deterministic, "
                        "nondeterministic,\nprobabilistic (those submodules' successors) or general; Successors lists a node's by kind.");
    bind_ground_general_module_definitions(general);
}

}  // namespace tyr::planning
