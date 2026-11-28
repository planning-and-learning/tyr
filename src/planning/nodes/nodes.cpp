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

#include "tyr/planning/nodes/nodes.hpp"

#include "../metric.hpp"
#include "tyr/declarations.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <urd/elements/view.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

namespace
{
/// The metric of a registered state of `repository` (its auxiliary value from the task's initial one).
template<TaskKind Kind>
ygg::float_t state_metric(const StateRepository<Kind>& repository, const urd::builder<State<Kind>, StateRepository<Kind>>& state)
{
    const auto& task = *repository.get_task();
    const auto state_context = StateContext<Kind>(repository, state, 0);
    return evaluate_metric(task.get_task().metric(), task.get_task().auxiliary_fterm_value(), state_context);
}
}

template<TaskKind Kind>
OwnedNodeBuilderView<Kind> get_initial_node(StateRepository<Kind>& repository, AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto state = ::tyr::planning::get_initial_state(repository, axiom_evaluator);
    const auto metric = state_metric(repository, *state);
    return OwnedNodeBuilderView<Kind>(NodeBuilder<Kind> { .state = std::move(state), .metric = metric }, &repository);
}

template<TaskKind Kind>
NodeBuilder<Kind> get_node(const StateRepository<Kind>& repository, urd::index<State<Kind>> state_index)
{
    auto state = ::tyr::planning::get_registered_state(repository, state_index);
    const auto metric = state_metric(repository, *state);
    return NodeBuilder<Kind> { .state = std::move(state), .metric = metric };
}

template<TaskKind Kind>
NodeBuilder<Kind> get_node(const StateRepository<Kind>& repository, const urd::data<Node<Kind>>& node)
{ return NodeBuilder<Kind> { .state = ::tyr::planning::get_registered_state(repository, node.state), .metric = node.metric }; }

template<TaskKind Kind>
NodeBuilder<Kind> get_node(const StateRepository<Kind>& repository, urd::index<Node<Kind>> node)
{
    const auto stored = repository.view(node);
    return NodeBuilder<Kind> { .state = ::tyr::planning::get_registered_state(repository, stored.state().index()), .metric = stored.metric() };
}

template OwnedNodeBuilderView<GroundTag> get_initial_node(StateRepository<GroundTag>&, AxiomEvaluator<GroundTag>&);
template NodeBuilder<GroundTag> get_node(const StateRepository<GroundTag>&, urd::index<State<GroundTag>>);
template NodeBuilder<GroundTag> get_node(const StateRepository<GroundTag>&, const urd::data<Node<GroundTag>>&);
template NodeBuilder<GroundTag> get_node(const StateRepository<GroundTag>&, urd::index<Node<GroundTag>>);
template OwnedNodeBuilderView<LiftedTag> get_initial_node(StateRepository<LiftedTag>&, AxiomEvaluator<LiftedTag>&);
template NodeBuilder<LiftedTag> get_node(const StateRepository<LiftedTag>&, urd::index<State<LiftedTag>>);
template NodeBuilder<LiftedTag> get_node(const StateRepository<LiftedTag>&, const urd::data<Node<LiftedTag>>&);
template NodeBuilder<LiftedTag> get_node(const StateRepository<LiftedTag>&, urd::index<Node<LiftedTag>>);

}
