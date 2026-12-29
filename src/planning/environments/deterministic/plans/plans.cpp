// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/plans/plans.hpp"

#include "../../../successors/temporal_transitions.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/metric.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/timeline_parts.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <urd/elements/data.hpp>
#include <urd/elements/view.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

namespace
{
/// The successor of `node` by `transition` in `environment`, its happening recorded into `recorder`,
/// checked (it can happen, and the open durative actions' over-all conditions hold in it);
/// std::invalid_argument otherwise, prefixed by `what`.
template<TaskKind Kind, typename Transition>
SuccessorBuilder<DeterministicTag, Kind> step(Environment<DeterministicTag, Kind>& environment,
                                              const UnextendedNodeBuilderView<Kind>& node,
                                              const Transition& transition,
                                              ScheduleRecorder& recorder,
                                              std::string_view what)
{
    auto successor = environment.successor(node, transition, recorder);
    if (!successor.has_value())
        throw std::invalid_argument(std::string(what) + ": a step of the plan cannot happen in the state it starts from.");
    auto& repository = *environment.state_repository();
    repository.find(*successor);
    if (!environment.successor_generator()->applicable(*successor, repository, *environment.axiom_evaluator()))
        throw std::invalid_argument(std::string(what) + ": a step of the plan violates an open durative action's over-all condition.");
    return std::move(*successor);
}

/// The schedule of a plan stepped through from `start`: the recorder its steps record into (begun at `start`'s network
/// in a temporal task; nothing is recorded otherwise), and finish, which gives the plan its schedule.
template<TaskKind Kind>
class PlanSchedule
{
public:
    PlanSchedule(Environment<DeterministicTag, Kind>& environment, const UnextendedNodeBuilderView<Kind>& start) :
        m_temporal(formalism::is_temporal(environment.successor_generator()->task()->task())),
        m_recorder(environment.state_repository()->buffers().template draw<ScheduleRecorder>())
    {
        if (m_temporal)
        {
            const auto state = start.state().unpack();
            const auto origin =
                origin_time(state.timeline().next_timed_literal(), start.context().task()->task().timed_literals().size(), start.accumulators().total_time);
            m_recorder->begin(TemporalNetworkBuilderView(&urd::record(state.timeline()).network, &start.context().template get<StateSymbolRepository>()),
                              origin);
        }
    }

    [[nodiscard]] ScheduleRecorder& recorder() noexcept { return *m_recorder; }

    /// Gives `plan`, stepped through to `goal`, its schedule: each step's time and duration at the earliest schedule, and
    /// its metric there (total-time the schedule's makespan: a later step may delay an earlier one).
    void finish(PlanBuilder<DeterministicTag, Kind>& plan, const UnextendedNodeBuilderView<Kind>& goal, AxiomEvaluator<Kind>& axioms, std::string_view what)
    {
        const auto extended = axioms.extend(goal);
        auto context = state_context_of<Kind>(extended);
        const auto& task = context.task();
        const auto condition = task.task().goal();
        if (!is_statically_applicable(condition, task.static_state()) || !reaches_goal(condition, context, axioms))
            throw std::invalid_argument(std::string(what) + ": the plan does not reach and maintain the goal or leaves a durative action open.");

        if (!m_temporal)
            return;
        const auto schedule = m_recorder->solve(goal.context().template get<StateSymbolRepository>());
        if (schedule.times.size() != plan.successors.size())
            throw std::logic_error("schedule_plan: each step of a plan is one happening.");
        context.accumulators().total_time = makespan(plan, schedule.times, context, axioms);
        plan.times.assign(schedule.times.begin(), schedule.times.end());
        plan.durations.assign(schedule.durations.begin(), schedule.durations.end());
        plan.schedule_metric = evaluate_metric(context);
    }

private:
    /// Independent actions can occur earlier than a timed literal preceding them in the plan. Undo only the
    /// literal's writes, using its predecessor for their previous values, and keep every action's effects.
    [[nodiscard]] static ygg::float_t makespan(const PlanBuilder<DeterministicTag, Kind>& plan,
                                               std::span<const ygg::float_t> times,
                                               const StateContext<Kind>& context,
                                               AxiomEvaluator<Kind>& axioms)
    {
        const auto& repository = context.fact_storage().context();
        const auto& task = context.task();
        const auto literals = task.task().timed_literals();
        auto next = context.timeline().next_timed_literal();
        auto finish = urd::built(plan.start_node).total_time;
        auto end = finish;
        for (std::size_t i = 0; i < times.size(); ++i)
        {
            end = std::max(end, times[i]);
            if (next.value == 0 || formalism::FloatCmp<ygg::float_t>::le(times[i], finish))
                continue;
            const auto step = urd::resolve(urd::built(plan.successors[i]), repository);
            if (!visit_transition(step.label(), []<typename V>(const V&) { return std::same_as<urd::view_kind_t<V>, TimedLiteralTransition>; }))
                finish = times[i];
        }
        if (next.value == 0)
            return end;
        if (formalism::FloatCmp<ygg::float_t>::le(end, finish))
            return finish;

        auto scratch = repository.state_builder();
        scratch->assign_contents(context);
        for (auto i = times.size(); i-- > 0;)
        {
            if (formalism::FloatCmp<ygg::float_t>::le(times[i], finish))
                continue;
            const auto& node = i == 0 ? plan.start_node : urd::built(plan.successors[i - 1]).node;
            const auto before = urd::resolve(urd::built(node), repository).state().unpack();
            const auto restore = [&](const auto& fact) { scratch->set(fact.variable(), before.value(fact.variable())); };
            while (next > before.timeline().next_timed_literal())
            {
                const auto timed_literal = literals[--next.value];
                std::ranges::for_each(timed_literal.add_facts(), restore);
                std::ranges::for_each(timed_literal.del_facts(), restore);
            }
            if (!is_dynamically_applicable(task.task().goal(), UnextendedStateBuilderView<Kind>(scratch.get(), &repository), context.accumulators(), axioms))
                return times[i];
        }
        return finish;
    }

    bool m_temporal;
    urd::handle<ScheduleRecorder> m_recorder;
};

/// The plan from `initial` through `count` known transitions, the i-th `transition(i)` (a label, or a successor's label
/// as its view reads it),
/// each successor registered; validated and scheduled as replay_plan says.
template<TaskKind Kind, typename TransitionOf>
PlanBuilder<DeterministicTag, Kind>
replay(Environment<DeterministicTag, Kind>& environment, const UnextendedNodeBuilderView<Kind>& initial, std::size_t count, const TransitionOf& transition)
{
    auto& states = *environment.state_repository();
    auto plan = PlanBuilder<DeterministicTag, Kind>();
    auto& start = urd::builder_of(plan.start_node, states.builders()) = urd::record(initial);
    auto node = urd::resolve(start, std::as_const(states));
    auto schedule = PlanSchedule<Kind>(environment, node);
    plan.successors.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        auto successor = step(environment, node, transition(i), schedule.recorder(), "replay_plan");
        auto& labeled = urd::builder_of(plan.successors.emplace_back(), states.builders()) = states.insert(successor).release();
        node = urd::resolve(urd::built(labeled.node), std::as_const(states));
    }
    schedule.finish(plan, node, *environment.axiom_evaluator(), "replay_plan");
    return plan;
}
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_plan(Environment<DeterministicTag, Kind>& environment, const UnextendedNodeBuilderView<Kind>& initial, std::span<const formalism::ActionRowView> actions)
{
    auto& states = *environment.state_repository();
    // Each step's label built in turn, valid for its step: the successor keeps a label of its own.
    auto label = TransitionVariantBuilder<Kind> {};
    return replay(environment,
                  initial,
                  actions.size(),
                  [&](std::size_t i)
                  {
                      build_action_transition(label, states.builders(), actions[i]);
                      return TransitionLabel<Kind>(&label, &states);
                  });
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind> replay_transitions(Environment<DeterministicTag, Kind>& environment,
                                                       const UnextendedNodeBuilderView<Kind>& initial,
                                                       std::span<const TransitionLabel<Kind>> transitions)
{
    return replay(environment, initial, transitions.size(), [&](std::size_t i) { return transitions[i]; });
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind> replay_transitions(Environment<DeterministicTag, Kind>& environment,
                                                       const UnextendedNodeBuilderView<Kind>& initial,
                                                       std::span<const TransitionVariantChildView<Kind>> transitions)
{
    return replay(environment, initial, transitions.size(), [&](std::size_t i) { return transitions[i]; });
}

template<TaskKind Kind>
void schedule_plan(Environment<DeterministicTag, Kind>& environment, PlanBuilder<DeterministicTag, Kind>& plan)
{
    if (!formalism::is_temporal(environment.successor_generator()->task()->task()))
        return;
    auto& states = *environment.state_repository();
    auto node = urd::resolve(urd::built(plan.start_node), std::as_const(states));
    auto schedule = PlanSchedule<Kind>(environment, node);
    for (const auto& labeled : plan.successors)
    {
        const auto view = urd::resolve(urd::built(labeled), std::as_const(states));
        static_cast<void>(step(environment, node, view.label(), schedule.recorder(), "schedule_plan"));
        node = urd::resolve(urd::built(urd::built(labeled).node), std::as_const(states));
    }
    schedule.finish(plan, node, *environment.axiom_evaluator(), "schedule_plan");
}

template void schedule_plan(Environment<DeterministicTag, GroundTag>&, PlanBuilder<DeterministicTag, GroundTag>&);
template void schedule_plan(Environment<DeterministicTag, LiftedTag>&, PlanBuilder<DeterministicTag, LiftedTag>&);
template PlanBuilder<DeterministicTag, GroundTag>
replay_plan(Environment<DeterministicTag, GroundTag>&, const UnextendedNodeBuilderView<GroundTag>&, std::span<const formalism::ActionRowView>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_plan(Environment<DeterministicTag, LiftedTag>&, const UnextendedNodeBuilderView<LiftedTag>&, std::span<const formalism::ActionRowView>);
template PlanBuilder<DeterministicTag, GroundTag>
replay_transitions(Environment<DeterministicTag, GroundTag>&, const UnextendedNodeBuilderView<GroundTag>&, std::span<const TransitionLabel<GroundTag>>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_transitions(Environment<DeterministicTag, LiftedTag>&, const UnextendedNodeBuilderView<LiftedTag>&, std::span<const TransitionLabel<LiftedTag>>);
template PlanBuilder<DeterministicTag, GroundTag> replay_transitions(Environment<DeterministicTag, GroundTag>&,
                                                                     const UnextendedNodeBuilderView<GroundTag>&,
                                                                     std::span<const TransitionVariantChildView<GroundTag>>);
template PlanBuilder<DeterministicTag, LiftedTag> replay_transitions(Environment<DeterministicTag, LiftedTag>&,
                                                                     const UnextendedNodeBuilderView<LiftedTag>&,
                                                                     std::span<const TransitionVariantChildView<LiftedTag>>);
}
