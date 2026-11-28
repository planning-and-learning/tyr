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

#include "tyr/planning/successors/transition_label.hpp"

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/ground/successor_generator.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <concepts>

namespace tyr::planning
{

template<TaskKind Kind>
formalism::ActionRowView intern_action_binding(SuccessorGenerator<Kind>& generator, formalism::Builder& builder, ActionBindingView<Kind> binding)
{
    generator.validate_action_binding(binding);
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        return binding;
    }
    else
    {
        // The borrowed binding's builder, interned as the repository interns a view of one.
        return generator.get_task()->get_repository()->insert(binding, builder).first;
    }
}

template formalism::ActionRowView intern_action_binding(SuccessorGenerator<GroundTag>&, formalism::Builder&, ActionBindingView<GroundTag>);
template formalism::ActionRowView intern_action_binding(SuccessorGenerator<LiftedTag>&, formalism::Builder&, ActionBindingView<LiftedTag>);

}
