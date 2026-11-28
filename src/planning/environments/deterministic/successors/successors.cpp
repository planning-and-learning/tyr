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

#include "tyr/planning/environments/deterministic/successors/successors.hpp"

#include "../../../metric.hpp"
#include "../../successors/check_repository.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/ground/successor_generator.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_label.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <concepts>
#include <type_traits>
#include <urd/elements/view.hpp>
#include <utility>
#include <vector>

namespace tyr::planning
{

template<TaskKind Kind>
bool find_successor(StateRepository<Kind>& repository, const std::type_identity_t<NodeBuilderView<Kind>>& node, SuccessorState<Kind>& successor_state)
{ return ::tyr::planning::find_state(repository, *successor_state.state, node.state(), successor_state.delta); }

template<TaskKind Kind>
void extend_successor(AxiomEvaluator<Kind>& axiom_evaluator, const std::type_identity_t<NodeBuilderView<Kind>>& node, SuccessorState<Kind>& successor_state)
{
    // A state that has its index is registered: the lookup gave it its derived atoms.
    if (successor_state.state->index.is_none())
        axiom_evaluator.compute_extended_state(*successor_state.state, node.context());
}

template<TaskKind Kind>
NodeBuilder<Kind>
register_successor(StateRepository<Kind>& repository, const std::type_identity_t<NodeBuilderView<Kind>>& node, SuccessorState<Kind>& successor_state)
{
    auto& state = *successor_state.state;
    const auto metric = evaluate_successor_metric(repository, state, successor_state.auxiliary_value);
    if (state.index.is_none())
        ::tyr::planning::register_extended_state(repository, state, node.state(), successor_state.delta);
    return NodeBuilder<Kind> { std::move(successor_state.state), metric };
}

template<TaskKind Kind>
NodeBuilder<Kind> successor_node(const std::type_identity_t<NodeBuilderView<Kind>>& node, SuccessorState<Kind>& successor_state)
{
    const auto metric = evaluate_successor_metric(node.context(), *successor_state.state, successor_state.auxiliary_value);
    return NodeBuilder<Kind> { std::move(successor_state.state), metric };
}

template<std::same_as<DeterministicTag> E, TaskKind Kind>
std::vector<OwnedLabeledNodeBuilderView<Kind>> get_successors(SuccessorGenerator<Kind>& generator,
                                                              StateRepository<Kind>& repository,
                                                              AxiomEvaluator<Kind>& axiom_evaluator,
                                                              const std::type_identity_t<NodeBuilderView<Kind>>& node,
                                                              bool intern)
{
    check_repository(repository, node);
    auto result = std::vector<OwnedLabeledNodeBuilderView<Kind>> {};
    auto builder = formalism::Builder {};
    for_each_successor<DeterministicTag>(generator,
                                         node,
                                         [&](const TransitionLabel<Kind>& transition, SuccessorState<Kind>& successor)
                                         {
                                             auto labeled = LabeledNodeBuilder<Kind> {};
                                             const auto binding = transition.binding.value();
                                             if (intern)
                                             {
                                                 find_successor(repository, node, successor);
                                                 extend_successor(axiom_evaluator, node, successor);
                                                 labeled.node = register_successor(repository, node, successor);
                                                 urd::store(labeled.label, intern_action_binding(generator, builder, binding));
                                             }
                                             else
                                             {
                                                 extend_successor(axiom_evaluator, node, successor);
                                                 labeled.node = successor_node(node, successor);
                                                 if constexpr (std::same_as<Kind, GroundTag>)
                                                 {
                                                     // A ground binding is its ground action's row, interned already.
                                                     urd::store(labeled.label, binding);
                                                 }
                                                 else
                                                 {
                                                     // A borrowed binding, kept as a row of the label's own.
                                                     using Row = ygg::Row<formalism::Action<LiftedTag>>;
                                                     auto& row = urd::builder_of(labeled.label,
                                                                                 [&repository]() -> urd::built_child<Row, StateRepository<Kind>>
                                                                                 { return ygg::formalism::checkout<Row>(repository.builders()); });
                                                     urd::store(row.relation, action_of(binding));
                                                     row.values.clear();
                                                     for (const auto value : binding.values())
                                                         row.values.push_back(value);
                                                 }
                                             }
                                             result.emplace_back(std::move(labeled), &repository);
                                             return true;
                                         });
    return result;
}

template std::vector<OwnedLabeledNodeBuilderView<GroundTag>> get_successors<DeterministicTag, GroundTag>(SuccessorGenerator<GroundTag>&,
                                                                                                         StateRepository<GroundTag>&,
                                                                                                         AxiomEvaluator<GroundTag>&,
                                                                                                         const NodeBuilderView<GroundTag>&,
                                                                                                         bool);
template std::vector<OwnedLabeledNodeBuilderView<LiftedTag>> get_successors<DeterministicTag, LiftedTag>(SuccessorGenerator<LiftedTag>&,
                                                                                                         StateRepository<LiftedTag>&,
                                                                                                         AxiomEvaluator<LiftedTag>&,
                                                                                                         const NodeBuilderView<LiftedTag>&,
                                                                                                         bool);
template bool find_successor(StateRepository<GroundTag>&, const NodeBuilderView<GroundTag>&, SuccessorState<GroundTag>&);
template void extend_successor(AxiomEvaluator<GroundTag>&, const NodeBuilderView<GroundTag>&, SuccessorState<GroundTag>&);
template NodeBuilder<GroundTag> register_successor(StateRepository<GroundTag>&, const NodeBuilderView<GroundTag>&, SuccessorState<GroundTag>&);
template NodeBuilder<GroundTag> successor_node(const NodeBuilderView<GroundTag>&, SuccessorState<GroundTag>&);
template bool find_successor(StateRepository<LiftedTag>&, const NodeBuilderView<LiftedTag>&, SuccessorState<LiftedTag>&);
template void extend_successor(AxiomEvaluator<LiftedTag>&, const NodeBuilderView<LiftedTag>&, SuccessorState<LiftedTag>&);
template NodeBuilder<LiftedTag> register_successor(StateRepository<LiftedTag>&, const NodeBuilderView<LiftedTag>&, SuccessorState<LiftedTag>&);
template NodeBuilder<LiftedTag> successor_node(const NodeBuilderView<LiftedTag>&, SuccessorState<LiftedTag>&);

}
