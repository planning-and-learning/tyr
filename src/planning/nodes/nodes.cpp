// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/declarations.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/metric.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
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
OwnedUnextendedNodeBuilderView<Kind> StateRepository<Kind>::initial_node()
{
    auto state = this->initial_state();
    const auto accumulators = initial_accumulators(*task());
    const auto metric = evaluate_metric(StateContext<Kind> { *this, *state, accumulators });
    return urd::resolve(UnextendedNodeBuilder<Kind> { .state = std::move(state),
                                                      .metric = metric,
                                                      .total_cost = accumulators.total_cost,
                                                      .total_time = accumulators.total_time },
                        *this);
}

template OwnedUnextendedNodeBuilderView<GroundTag> StateRepository<GroundTag>::initial_node();
template OwnedUnextendedNodeBuilderView<LiftedTag> StateRepository<LiftedTag>::initial_node();
}
