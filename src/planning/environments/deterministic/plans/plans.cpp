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

#include "tyr/planning/environments/deterministic/plans/plans.hpp"

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/environments/deterministic/successors/successors.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/nodes/nodes.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/ground/successor_generator.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <span>
#include <urd/elements/view.hpp>
#include <utility>

namespace tyr::planning
{

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind> replay_plan(const urd::data<Node<Kind>>& initial,
                                                std::span<const formalism::ActionRowView> actions,
                                                SuccessorGenerator<Kind>& generator,
                                                StateRepository<Kind>& states,
                                                AxiomEvaluator<Kind>& axioms)
{
    auto plan = PlanBuilder<DeterministicTag, Kind>();
    urd::builder_of(plan.start_node, states.builders()) = get_node(states, initial);
    plan.labeled_succ_nodes.reserve(actions.size());
    auto successor = SuccessorState<Kind> {};
    for (const auto action : actions)
    {
        const auto& source = urd::built(plan.labeled_succ_nodes.empty() ? plan.start_node : urd::built(plan.labeled_succ_nodes.back()).node);
        const auto source_view = urd::resolve(source, std::as_const(states));
        successor.state = ::tyr::planning::get_state_builder(states);
        successor.auxiliary_value = generator.generate_successor_state(source_view, action, *successor.state, successor.delta);
        find_successor(states, source_view, successor);
        extend_successor(axioms, source_view, successor);
        auto& labeled = urd::builder_of(plan.labeled_succ_nodes.emplace_back(), states.builders());
        urd::store(labeled.label, action.index());
        urd::builder_of(labeled.node, states.builders()) = register_successor(states, source_view, successor);
    }
    return plan;
}

template PlanBuilder<DeterministicTag, GroundTag> replay_plan(const urd::data<Node<GroundTag>>&,
                                                              std::span<const formalism::ActionRowView>,
                                                              SuccessorGenerator<GroundTag>&,
                                                              StateRepository<GroundTag>&,
                                                              AxiomEvaluator<GroundTag>&);
template PlanBuilder<DeterministicTag, LiftedTag> replay_plan(const urd::data<Node<LiftedTag>>&,
                                                              std::span<const formalism::ActionRowView>,
                                                              SuccessorGenerator<LiftedTag>&,
                                                              StateRepository<LiftedTag>&,
                                                              AxiomEvaluator<LiftedTag>&);

}
