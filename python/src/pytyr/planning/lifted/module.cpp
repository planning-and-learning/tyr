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
    auto nondeterministic = m.def_submodule("nondeterministic", "An adversary picks one of a transition's outcomes (oneof).");
    bind_lifted_nondeterministic_module_definitions(nondeterministic);
    auto probabilistic = m.def_submodule("probabilistic", "Chance draws one of a transition's outcomes (probabilistic).");
    bind_lifted_probabilistic_module_definitions(probabilistic);
    auto general = m.def_submodule("general", "An adversary picks a distribution, chance draws an outcome from it.");
    bind_lifted_general_module_definitions(general);
}

}  // namespace tyr::planning
