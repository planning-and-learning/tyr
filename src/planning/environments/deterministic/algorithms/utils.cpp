// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"

#include "tyr/planning/nodes/metric.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace tyr::planning
{

template<TaskKind Kind>
NodeBuilder<Kind> normalize_start_node(Task<Kind>& task,
                                       StateRepository<Kind>& state_repository,
                                       AxiomEvaluator<Kind>& axiom_evaluator,
                                       const std::optional<OwnedNodeBuilderView<Kind>>& start_node)
{
    if (state_repository.task().get() != &task)
        throw std::invalid_argument("normalize_start_node(...): state repository belongs to a different task.");
    if (axiom_evaluator.task().get() != &task)
        throw std::invalid_argument("normalize_start_node(...): axiom evaluator belongs to a different task.");
    if (!start_node)
        return state_repository.initial_node(axiom_evaluator).release();

    const auto& source = start_node->context();
    if (source.task().get() != &task)
        throw std::invalid_argument("normalize_start_node(...): start node belongs to a different task.");
    const auto metric = start_node->metric();
    if (!std::isfinite(metric))
        throw std::runtime_error("normalize_start_node(...): start node metric value is not finite.");

    const auto source_state = source.registered_state(start_node->state().index());
    auto node = NodeBuilder<Kind>();
    node.state = state_repository.insert(urd::resolve(*source_state, source));
    node.metric = metric;
    node.total_cost = start_node->total_cost();
    node.total_time = start_node->total_time();
    return node;
}

template NodeBuilder<GroundTag> normalize_start_node(Task<GroundTag>& task,
                                                     StateRepository<GroundTag>& state_repository,
                                                     AxiomEvaluator<GroundTag>& axiom_evaluator,
                                                     const std::optional<OwnedNodeBuilderView<GroundTag>>& start_node);
template NodeBuilder<LiftedTag> normalize_start_node(Task<LiftedTag>& task,
                                                     StateRepository<LiftedTag>& state_repository,
                                                     AxiomEvaluator<LiftedTag>& axiom_evaluator,
                                                     const std::optional<OwnedNodeBuilderView<LiftedTag>>& start_node);
}
