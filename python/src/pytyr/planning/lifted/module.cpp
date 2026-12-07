// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/lifted/module.hpp"

#include "pytyr/planning/lifted/deterministic/module.hpp"
#include "pytyr/planning/lifted/general/module.hpp"
#include "pytyr/planning/lifted/nondeterministic/module.hpp"
#include "pytyr/planning/lifted/probabilistic/module.hpp"
#include "pytyr/planning/planning.hpp"
#include "pytyr/planning/programs/lifted/programs.hpp"
#include "pytyr/planning/programs/programs.hpp"
#include "pytyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/states/state_repository.hpp"

#include <tyr/planning/programs/lifted/action.hpp>

namespace tyr::planning
{

void bind_lifted_module_definitions(nb::module_& m)
{
    bind_lifted_task(m);

    bind_programs<LiftedTag>(m);
    bind_lifted_programs(m);

    bind_kind_definitions<LiftedTag>(m);

    // An environment each: what nature does once a transition is chosen.
    auto deterministic = m.def_submodule("deterministic",
                                         "The deterministic environment on lifted tasks.\n\nOne successor state per transition: what nature does not touch. "
                                         "Its plans are sequences of successors, and its\nsubmodules are the search algorithms.");
    bind_lifted_deterministic_module_definitions(deterministic);
    auto nondeterministic =
        m.def_submodule("nondeterministic",
                        "The nondeterministic environment on lifted tasks.\n\nA transition has several outcomes, all listed, without probabilities (oneof).");
    bind_lifted_nondeterministic_module_definitions(nondeterministic);
    auto probabilistic = m.def_submodule("probabilistic",
                                         "The probabilistic environment on lifted tasks.\n\nAll of a transition's outcomes listed, each with its probability "
                                         "(probabilistic effects): their probabilities sum to 1.");
    bind_lifted_probabilistic_module_definitions(probabilistic);
    auto general =
        m.def_submodule("general",
                        "The general environment on lifted tasks.\n\nAll of a transition's distributions over outcomes listed, each with all its outcomes and "
                        "their probabilities (oneof\nand probabilistic effects, in any nesting).\nEach successor is of the kind its shape is: deterministic, "
                        "nondeterministic,\nprobabilistic (those submodules' successors) or general; Successors lists a node's by kind.");
    bind_lifted_general_module_definitions(general);
}

}  // namespace tyr::planning
