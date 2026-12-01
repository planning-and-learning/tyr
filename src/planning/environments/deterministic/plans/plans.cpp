// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/planning/environments/deterministic/plans/plans.hpp"

#include "../../../nodes/metric.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/strategies/goal.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/ground/successor_generator.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"
#include "tyr/planning/successors/symbolic_scope.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/tasks/task.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <stdexcept>
#include <urd/elements/clone.hpp>
#include <urd/elements/view.hpp>
#include <utility>

namespace tyr::planning
{

namespace
{
/// The plan from `initial` through `count` known transitions, the i-th stored by `store(i)` (its key in the
/// environment's state repository), each successor registered; validated and scheduled as replay_plan says.
template<TaskKind Kind, typename Store>
PlanBuilder<DeterministicTag, Kind>
replay(Environment<DeterministicTag, Kind>& environment, const urd::data<Node<Kind>>& initial, std::size_t count, const Store& store)
{
    auto& generator = *environment.successor_generator();
    auto& states = *environment.state_repository();
    auto& axioms = *environment.axiom_evaluator();
    auto plan = PlanBuilder<DeterministicTag, Kind>();
    urd::builder_of(plan.start_node, states.builders()) = urd::record(urd::resolve(initial, std::as_const(states)).unpack());
    plan.labeled_succ_nodes.reserve(count);
    for (std::size_t step = 0; step < count; ++step)
    {
        const auto& source = urd::built(plan.labeled_succ_nodes.empty() ? plan.start_node : urd::built(plan.labeled_succ_nodes.back()).node);
        const auto source_view = urd::resolve(source, std::as_const(states));
        const auto stored = urd::resolve(store(step), std::as_const(states));
        auto successor = environment.successor(source_view, stored);
        if (successor.state == nullptr)
            throw std::invalid_argument("replay_plan: a step of the plan cannot happen in the state it is applied in.");
        states.find(successor);
        axioms.extend(successor);
        if (!generator.applicable(successor, *environment.monitors()))
            throw std::invalid_argument("replay_plan: a step of the plan violates an open durative action's over-all condition.");
        urd::builder_of(plan.labeled_succ_nodes.emplace_back(), states.builders()) = states.insert(successor);
    }
    // The plan reaches the goal, as a search checks it (ConjunctiveGoalStrategy).
    const auto& start = urd::built(urd::built(plan.start_node).state);
    const auto& last = urd::built(urd::built(plan.labeled_succ_nodes.empty() ? plan.start_node : urd::built(plan.labeled_succ_nodes.back()).node).state);
    auto goal = ConjunctiveGoalStrategy<Kind>(states.task(), environment.monitors());
    if (!goal.is_dynamic_goal_satisfied(StateBuilderView<Kind>(&start, &states), StateBuilderView<Kind>(&last, &states)))
        throw std::invalid_argument("replay_plan: the plan does not reach the goal.");
    schedule_plan(environment, plan);
    return plan;
}
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_plan(Environment<DeterministicTag, Kind>& environment, const urd::data<Node<Kind>>& initial, std::span<const formalism::ActionRowView> actions)
{
    auto& states = *environment.state_repository();
    const auto temporal = formalism::is_temporal(states.task()->task());
    return replay(environment,
                  initial,
                  actions.size(),
                  [&](std::size_t step)
                  {
                      const auto action = actions[step];
                      auto transition = urd::data<Transition> {};
                      transition.kind = temporal && formalism::is_durative(action.relation()) ? TransitionKind::START : TransitionKind::APPLY;
                      transition.binding = action.index();
                      return states.insert(transition).first.index();
                  });
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_transitions(Environment<DeterministicTag, Kind>& environment, const urd::data<Node<Kind>>& initial, std::span<const TransitionLabel<Kind>> transitions)
{
    auto& states = *environment.state_repository();
    return replay(environment, initial, transitions.size(), [&](std::size_t step) { return states.insert(transitions[step]); });
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_transitions(Environment<DeterministicTag, Kind>& environment, const urd::data<Node<Kind>>& initial, std::span<const urd::index<Transition>> transitions)
{
    return replay(environment, initial, transitions.size(), [&](std::size_t step) { return transitions[step]; });
}

template<TaskKind Kind>
void schedule_plan(Environment<DeterministicTag, Kind>& environment, PlanBuilder<DeterministicTag, Kind>& plan)
{
    auto& generator = *environment.successor_generator();
    if (!formalism::is_temporal(generator.task()->task()))
        return;
    auto& states = *environment.state_repository();
    auto& axioms = *environment.axiom_evaluator();
    const auto node_of = [&](std::size_t step) -> const NodeBuilder<Kind>&
    { return urd::built(step == 0 ? plan.start_node : urd::built(plan.labeled_succ_nodes[step - 1]).node); };

    auto recorder = states.buffers().template draw<ScheduleRecorder>();
    {
        const auto start = urd::resolve(node_of(0), std::as_const(states)).state().unpack();
        recorder->begin(urd::record(start.timeline()));
    }
    const auto base = static_cast<std::size_t>(urd::record(urd::resolve(node_of(0), std::as_const(states)).state().unpack().timeline()).network.size());

    // Recording while each step's transition happens again; none once done, whatever ends the replay.
    struct Recording
    {
        SuccessorGenerator<Kind>* generator;

        Recording(SuccessorGenerator<Kind>& generator_, ScheduleRecorder& recorder) : generator(&generator_) { generator->set_schedule_recorder(&recorder); }

        Recording(const Recording&) = delete;
        Recording& operator=(const Recording&) = delete;
        Recording(Recording&&) = delete;
        Recording& operator=(Recording&&) = delete;

        ~Recording() { generator->set_schedule_recorder(nullptr); }
    };

    {
        const auto recording = Recording(generator, *recorder);
        for (std::size_t step = 0; step < plan.labeled_succ_nodes.size(); ++step)
        {
            const auto source = urd::resolve(node_of(step), std::as_const(states));
            const auto label = urd::resolve(urd::built(plan.labeled_succ_nodes[step]), std::as_const(states)).label();
            auto successor = environment.successor(source, label);
            if (successor.state == nullptr)
                throw std::invalid_argument("schedule_plan: a step of the plan cannot happen in the state it starts from.");
            states.find(successor);
            axioms.extend(successor);
            if (!generator.applicable(successor, *environment.monitors()))
                throw std::invalid_argument("schedule_plan: a step of the plan violates an open durative action's over-all condition.");
        }
    }

    // The goal's constraints over durations in the last state (as the goal strategy commits them).
    const auto last = urd::resolve(node_of(plan.labeled_succ_nodes.size()), std::as_const(states)).state().unpack();
    auto context = StateContext<Kind>(*states.task(), last);
    const auto& parts = urd::record(context.timeline());
    auto scope = states.buffers().template draw<SymbolicScope>();
    scope->begin(parts);
    if (!is_dynamically_applicable(states.task()->task().goal(), context.with_symbolic(*scope, Commit {})))
        throw std::invalid_argument("schedule_plan: the plan does not reach the goal.");
    auto with_goal = urd::clone(parts);
    scope->write_into(with_goal);
    recorder->record(with_goal);

    // The metric and total-cost of the node it ends in where they depend on durations not fixed yet: expressions of the
    // recording, the metric what the schedule minimizes (direction-normalized).
    const auto goal = urd::resolve(node_of(plan.labeled_succ_nodes.size()), std::as_const(states));
    const auto accumulators = goal.accumulators();
    auto expressions = states.buffers().template draw<SymbolicScope>();
    expressions->begin(parts);
    const auto goal_context = StateContext<Kind>(*states.task(), last, accumulators);
    const auto metric = goal.metric_fixed() ?
                            expressions->number(goal.metric()) :
                            symbolic_metric(goal_context, *expressions, metric_violations(goal_context, *environment.monitors()));
    const auto total = symbolic_total_cost(goal_context, *expressions);
    auto with_expressions = urd::clone(parts);
    expressions->write_into(with_expressions);
    // A node of the expressions as a node of the recording: a number as its own, an expression imported.
    const auto recorded = [&](SymbolicNodePosition node)
    {
        if (const auto value = expressions->number_of(node); value.has_value())
            return recorder->constant(*value);
        return recorder->import_expression(with_expressions, node);
    };
    const auto metric_node = recorded(metric);
    const auto total_node = recorded(total);
    auto objective = std::optional<ScheduleRecorder::Objective> {};
    if (!expressions->number_of(metric).has_value())
        objective = ScheduleRecorder::Objective { metric_node, states.task()->task().direction() != formalism::OptimizationDirection::Maximize };

    const auto schedule = recorder->solve(generator.solver(), objective);
    plan.times.clear();
    plan.durations.clear();
    for (std::size_t step = 0; step < plan.labeled_succ_nodes.size(); ++step)
    {
        plan.times.push_back(schedule.times.at(base + step));
        plan.durations.push_back(schedule.durations.at(base + step));
    }
    plan.schedule_metric = ygg::FloatTolerance<ygg::float_t>::canonicalize(recorder->value_at(schedule, metric_node));
    plan.schedule_total_cost = ygg::FloatTolerance<ygg::float_t>::canonicalize(recorder->value_at(schedule, total_node));
    plan.schedule_optimal = schedule.optimal;
}

template void schedule_plan(Environment<DeterministicTag, GroundTag>&, PlanBuilder<DeterministicTag, GroundTag>&);
template void schedule_plan(Environment<DeterministicTag, LiftedTag>&, PlanBuilder<DeterministicTag, LiftedTag>&);
template PlanBuilder<DeterministicTag, GroundTag>
replay_plan(Environment<DeterministicTag, GroundTag>&, const urd::data<Node<GroundTag>>&, std::span<const formalism::ActionRowView>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_plan(Environment<DeterministicTag, LiftedTag>&, const urd::data<Node<LiftedTag>>&, std::span<const formalism::ActionRowView>);
template PlanBuilder<DeterministicTag, GroundTag>
replay_transitions(Environment<DeterministicTag, GroundTag>&, const urd::data<Node<GroundTag>>&, std::span<const TransitionLabel<GroundTag>>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_transitions(Environment<DeterministicTag, LiftedTag>&, const urd::data<Node<LiftedTag>>&, std::span<const TransitionLabel<LiftedTag>>);
template PlanBuilder<DeterministicTag, GroundTag>
replay_transitions(Environment<DeterministicTag, GroundTag>&, const urd::data<Node<GroundTag>>&, std::span<const urd::index<Transition>>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_transitions(Environment<DeterministicTag, LiftedTag>&, const urd::data<Node<LiftedTag>>&, std::span<const urd::index<Transition>>);

}
