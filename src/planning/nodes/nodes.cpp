// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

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
    const auto& task = *repository.task();
    const auto state_context = StateContext<Kind>(repository, state, 0);
    return evaluate_metric(task.task().metric(), task.task().auxiliary_fterm_value(), state_context);
}
}

// StateRepository::initial_node is defined here, beside what computes a node's metric: the repository's other members
// are in state_repository.cpp.
template<TaskKind Kind>
OwnedNodeBuilderView<Kind> StateRepository<Kind>::initial_node(AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto state = ::tyr::planning::initial_state(*this, axiom_evaluator);
    const auto metric = state_metric(*this, *state);
    return OwnedNodeBuilderView<Kind>(NodeBuilder<Kind> { .index = {}, .state = std::move(state), .metric = metric }, this);
}

template OwnedNodeBuilderView<GroundTag> StateRepository<GroundTag>::initial_node(AxiomEvaluator<GroundTag>&);
template OwnedNodeBuilderView<LiftedTag> StateRepository<LiftedTag>::initial_node(AxiomEvaluator<LiftedTag>&);

}
