// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"

#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/nodes/metric.hpp"
#include "tyr/planning/require_same_task.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/timeline_parts.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace tyr::planning
{

template<TaskKind Kind>
UnextendedNodeBuilder<Kind> normalize_start_node(const Environment<DeterministicTag, Kind>& environment,
                                                 const std::optional<OwnedUnextendedNodeBuilderView<Kind>>& start_node)
{
    auto& state_repository = *environment.state_repository();
    const auto& task = *state_repository.task();
    if (!start_node)
        return state_repository.initial_node().release();

    const auto& source = start_node->context();
    require_same_task<Kind>("normalize_start_node(...): start node belongs to a different task.", state_repository, source);
    const auto metric = start_node->metric();
    if (!std::isfinite(metric))
        throw std::runtime_error("normalize_start_node(...): start node metric value is not finite.");

    const auto source_state = source.registered_state(start_node->state().index());
    const auto literals = task.task().timed_literals();
    const auto next = urd::built(source_state->timeline).next_timed_literal.value;
    if (next < literals.size() && formalism::FloatCmp<ygg::float_t>::gt(start_node->total_time(), literals[next].time()))
        throw std::invalid_argument("normalize_start_node(...): start node total time passes a timed initial literal its state has not seen.");
    auto node = UnextendedNodeBuilder<Kind>();
    node.state = state_repository.insert(urd::resolve(*source_state, source));
    node.metric = metric;
    node.total_cost = start_node->total_cost();
    node.total_time = start_node->total_time();
    return node;
}

template UnextendedNodeBuilder<GroundTag> normalize_start_node(const Environment<DeterministicTag, GroundTag>& environment,
                                                               const std::optional<OwnedUnextendedNodeBuilderView<GroundTag>>& start_node);
template UnextendedNodeBuilder<LiftedTag> normalize_start_node(const Environment<DeterministicTag, LiftedTag>& environment,
                                                               const std::optional<OwnedUnextendedNodeBuilderView<LiftedTag>>& start_node);
}
