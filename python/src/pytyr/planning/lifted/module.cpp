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
    auto deterministic = m.def_submodule("deterministic", "One successor state per transition.");
    bind_lifted_deterministic_module_definitions(deterministic);
    auto nondeterministic = m.def_submodule("nondeterministic", "A transition has several outcomes, all listed, without probabilities (oneof).");
    bind_lifted_nondeterministic_module_definitions(nondeterministic);
    auto probabilistic = m.def_submodule("probabilistic", "All of a transition's outcomes listed, each with its probability (probabilistic effects).");
    bind_lifted_probabilistic_module_definitions(probabilistic);
    auto general = m.def_submodule("general", "All of a transition's distributions over outcomes listed, each with all its outcomes and their probabilities.");
    bind_lifted_general_module_definitions(general);
}

}  // namespace tyr::planning
