// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/plans/plans.hpp"

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/metric.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <urd/elements/view.hpp>
#include <utility>

namespace tyr::planning
{

namespace
{
/// The successor of `node` by `transition` in `environment`, its happening recorded into `recorder`, closed under the
/// axioms and checked (it can happen, and the open durative actions' over-all conditions hold in it);
/// std::invalid_argument otherwise, prefixed by `what`.
template<TaskKind Kind, typename Transition>
SuccessorBuilder<DeterministicTag, Kind> step(Environment<DeterministicTag, Kind>& environment,
                                              const NodeBuilderView<Kind>& node,
                                              const Transition& transition,
                                              ScheduleRecorder& recorder,
                                              std::string_view what)
{
    auto successor = environment.successor(node, transition, recorder);
    if (!successor.has_value())
        throw std::invalid_argument(std::string(what) + ": a step of the plan cannot happen in the state it starts from.");
    auto& repository = *environment.state_repository();
    repository.find(*successor);
    environment.axiom_evaluator()->extend(*successor, repository);
    if (!environment.successor_generator()->applicable(*successor, repository))
        throw std::invalid_argument(std::string(what) + ": a step of the plan violates an open durative action's over-all condition.");
    return std::move(*successor);
}

/// The schedule of a plan stepped through from `start`: the recorder its steps record into (begun at `start`'s network
/// in a temporal task; nothing is recorded otherwise), and finish, which gives the plan its schedule.
template<TaskKind Kind>
class PlanSchedule
{
public:
    PlanSchedule(Environment<DeterministicTag, Kind>& environment, const NodeBuilderView<Kind>& start) :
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
    void finish(PlanBuilder<DeterministicTag, Kind>& plan, const NodeBuilderView<Kind>& goal)
    {
        if (!m_temporal)
            return;
        const auto schedule = m_recorder->solve(goal.context().template get<StateSymbolRepository>());
        if (schedule.times.size() != plan.successors.size())
            throw std::logic_error("schedule_plan: each step of a plan is one happening.");
        plan.times.assign(schedule.times.begin(), schedule.times.end());
        plan.durations.assign(schedule.durations.begin(), schedule.durations.end());
        auto accumulators = goal.accumulators();
        accumulators.total_time = std::ranges::empty(schedule.times) ? ygg::float_t { 0 } : std::ranges::max(schedule.times);
        plan.schedule_metric = evaluate_metric(StateContext<Kind>(*goal.context().task(), goal.state().unpack(), accumulators));
    }

private:
    bool m_temporal;
    urd::handle<ScheduleRecorder> m_recorder;
};

/// std::invalid_argument, prefixed by `what`, unless `node`'s state reaches the task's goal (reaches_goal).
template<TaskKind Kind>
void require_goal(const NodeBuilderView<Kind>& node, std::string_view what)
{
    if (!reaches_goal(node.context().task()->task().goal(), StateContext<Kind>(*node.context().task(), node.state().unpack())))
        throw std::invalid_argument(std::string(what) + ": the plan does not reach the goal (or leaves a durative action open).");
}

/// The plan from `initial` through `count` known transitions, the i-th `transition(i)` (a label, or a successor's label
/// as its view reads it),
/// each successor registered; validated and scheduled as replay_plan says.
template<TaskKind Kind, typename TransitionOf>
PlanBuilder<DeterministicTag, Kind>
replay(Environment<DeterministicTag, Kind>& environment, const NodeBuilderView<Kind>& initial, std::size_t count, const TransitionOf& transition)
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
        auto& labeled = urd::builder_of(plan.successors.emplace_back(), states.builders()) = states.insert(successor);
        node = urd::resolve(urd::built(labeled.node), std::as_const(states));
    }
    require_goal(node, "replay_plan");
    schedule.finish(plan, node);
    return plan;
}
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_plan(Environment<DeterministicTag, Kind>& environment, const NodeBuilderView<Kind>& initial, std::span<const formalism::ActionRowView> actions)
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
PlanBuilder<DeterministicTag, Kind>
replay_transitions(Environment<DeterministicTag, Kind>& environment, const NodeBuilderView<Kind>& initial, std::span<const TransitionLabel<Kind>> transitions)
{
    return replay(environment, initial, transitions.size(), [&](std::size_t i) { return transitions[i]; });
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind> replay_transitions(Environment<DeterministicTag, Kind>& environment,
                                                       const NodeBuilderView<Kind>& initial,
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
    require_goal(node, "schedule_plan");
    schedule.finish(plan, node);
}

template void schedule_plan(Environment<DeterministicTag, GroundTag>&, PlanBuilder<DeterministicTag, GroundTag>&);
template void schedule_plan(Environment<DeterministicTag, LiftedTag>&, PlanBuilder<DeterministicTag, LiftedTag>&);
template PlanBuilder<DeterministicTag, GroundTag>
replay_plan(Environment<DeterministicTag, GroundTag>&, const NodeBuilderView<GroundTag>&, std::span<const formalism::ActionRowView>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_plan(Environment<DeterministicTag, LiftedTag>&, const NodeBuilderView<LiftedTag>&, std::span<const formalism::ActionRowView>);
template PlanBuilder<DeterministicTag, GroundTag>
replay_transitions(Environment<DeterministicTag, GroundTag>&, const NodeBuilderView<GroundTag>&, std::span<const TransitionLabel<GroundTag>>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_transitions(Environment<DeterministicTag, LiftedTag>&, const NodeBuilderView<LiftedTag>&, std::span<const TransitionLabel<LiftedTag>>);
template PlanBuilder<DeterministicTag, GroundTag>
replay_transitions(Environment<DeterministicTag, GroundTag>&, const NodeBuilderView<GroundTag>&, std::span<const TransitionVariantChildView<GroundTag>>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_transitions(Environment<DeterministicTag, LiftedTag>&, const NodeBuilderView<LiftedTag>&, std::span<const TransitionVariantChildView<LiftedTag>>);

}
