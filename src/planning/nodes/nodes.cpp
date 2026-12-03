// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/nodes/metric.hpp"
#include "tyr/declarations.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <urd/elements/view.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/builder.hpp>

namespace tyr::planning
{

// StateRepository::initial_node is defined here, beside what computes a node's metric (its accumulators the task's
// initial ones): the repository's other members are in state_repository.cpp.
template<TaskKind Kind>
OwnedNodeBuilderView<Kind> StateRepository<Kind>::initial_node(AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto state = this->initial_state(axiom_evaluator);
    const auto accumulators = initial_accumulators(*task());
    const auto metric = evaluate_successor_metric(*this, *state, accumulators);
    return OwnedNodeBuilderView<Kind>(NodeBuilder<Kind> { .index = {},
                                                          .state = std::move(state),
                                                          .metric = metric,
                                                          .total_cost = accumulators.total_cost,
                                                          .total_time = accumulators.total_time },
                                      this);
}

template OwnedNodeBuilderView<GroundTag> StateRepository<GroundTag>::initial_node(AxiomEvaluator<GroundTag>&);
template OwnedNodeBuilderView<LiftedTag> StateRepository<LiftedTag>::initial_node(AxiomEvaluator<LiftedTag>&);

}
