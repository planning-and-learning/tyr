// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "metric.hpp"
#include "tyr/declarations.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/monitors/monitor_program.hpp"
#include "tyr/planning/states/symbolic_expression.hpp"
#include "tyr/planning/successors/symbolic_scope.hpp"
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
                                                          .metric = metric.value,
                                                          .total_cost = accumulators.total_cost,
                                                          .total_time = accumulators.total_time,
                                                          .metric_fixed = metric.fixed },
                                      this);
}

template<TaskKind Kind>
SymbolicExpression metric_expression(const StateBuilderView<Kind>& state, const Accumulators& accumulators, const MonitorProgram<Kind>& monitors)
{
    const auto context = StateContext<Kind>(*state.context().task(), state, accumulators);
    auto scope = state.context().buffers().template draw<SymbolicScope>();
    scope->begin(urd::record(context.timeline()));
    const auto metric = symbolic_metric(context, *scope, metric_violations(context, monitors));
    if (const auto value = scope->number_of(metric); value.has_value())
        return SymbolicExpression::constant(*value);
    return SymbolicExpression::of(scope->nodes, metric);
}

template<TaskKind Kind>
SymbolicExpression total_cost_expression(const StateBuilderView<Kind>& state, const Accumulators& accumulators)
{
    auto context = StateContext<Kind>(*state.context().task(), state, accumulators);
    auto scope = state.context().buffers().template draw<SymbolicScope>();
    scope->begin(urd::record(context.timeline()));
    const auto total_cost = symbolic_total_cost(context, *scope);
    if (const auto value = scope->number_of(total_cost); value.has_value())
        return SymbolicExpression::constant(*value);
    return SymbolicExpression::of(scope->nodes, total_cost);
}

template<TaskKind Kind>
std::vector<ygg::float_t> preference_violations(const StateBuilderView<Kind>& state, const Accumulators& accumulators, const MonitorProgram<Kind>& monitors)
{ return preference_violations<Kind>(StateContext<Kind>(*state.context().task(), state, accumulators), monitors); }

template std::vector<ygg::float_t> preference_violations(const StateBuilderView<GroundTag>&, const Accumulators&, const MonitorProgram<GroundTag>&);
template std::vector<ygg::float_t> preference_violations(const StateBuilderView<LiftedTag>&, const Accumulators&, const MonitorProgram<LiftedTag>&);
template SymbolicExpression metric_expression(const StateBuilderView<GroundTag>&, const Accumulators&, const MonitorProgram<GroundTag>&);
template SymbolicExpression metric_expression(const StateBuilderView<LiftedTag>&, const Accumulators&, const MonitorProgram<LiftedTag>&);
template SymbolicExpression total_cost_expression(const StateBuilderView<GroundTag>&, const Accumulators&);
template SymbolicExpression total_cost_expression(const StateBuilderView<LiftedTag>&, const Accumulators&);

template OwnedNodeBuilderView<GroundTag> StateRepository<GroundTag>::initial_node(AxiomEvaluator<GroundTag>&);
template OwnedNodeBuilderView<LiftedTag> StateRepository<LiftedTag>::initial_node(AxiomEvaluator<LiftedTag>&);

}
