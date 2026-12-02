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
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/tasks/task.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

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
/// The successor of `node` by `transition` in `environment`, closed under the axioms and checked (it can happen, and the
/// open durative actions' over-all conditions hold in it); std::invalid_argument otherwise, prefixed by `what`.
template<TaskKind Kind, typename Transition>
SuccessorBuilder<DeterministicTag, Kind>
step(Environment<DeterministicTag, Kind>& environment, const NodeBuilderView<Kind>& node, const Transition& transition, std::string_view what)
{
    auto successor = environment.successor(node, transition);
    if (successor.state == nullptr)
        throw std::invalid_argument(std::string(what) + ": a step of the plan cannot happen in the state it starts from.");
    environment.state_repository()->find(successor);
    environment.axiom_evaluator()->extend(successor);
    if (!environment.successor_generator()->applicable(successor))
        throw std::invalid_argument(std::string(what) + ": a step of the plan violates an open durative action's over-all condition.");
    return successor;
}

/// The schedule of a plan being stepped through from `start` in a temporal task (nothing otherwise): while it lives, the
/// generator records each happening it generates; finish gives the plan its schedule.
template<TaskKind Kind>
class PlanSchedule
{
public:
    PlanSchedule(Environment<DeterministicTag, Kind>& environment, const NodeBuilderView<Kind>& start) :
        m_environment(&environment),
        m_temporal(formalism::is_temporal(environment.successor_generator()->task()->task())),
        m_recorder(environment.state_repository()->buffers().template draw<ScheduleRecorder>())
    {
        if (!m_temporal)
            return;
        m_recorder->begin(urd::record(start.state().unpack().timeline()).network);
        m_base = m_recorder->global.size();
        environment.successor_generator()->set_schedule_recorder(&*m_recorder);
    }

    PlanSchedule(const PlanSchedule&) = delete;
    PlanSchedule& operator=(const PlanSchedule&) = delete;
    PlanSchedule(PlanSchedule&&) = delete;
    PlanSchedule& operator=(PlanSchedule&&) = delete;

    ~PlanSchedule()
    {
        if (m_temporal)
            m_environment->successor_generator()->set_schedule_recorder(nullptr);
    }

    /// Gives `plan`, stepped through to `goal`, its schedule: each step's time and duration at the earliest schedule, and
    /// its metric there (total-time the schedule's makespan: a later step may delay an earlier one).
    void finish(PlanBuilder<DeterministicTag, Kind>& plan, const NodeBuilderView<Kind>& goal)
    {
        if (!m_temporal)
            return;
        m_environment->successor_generator()->set_schedule_recorder(nullptr);
        m_temporal = false;
        const auto schedule = m_recorder->solve();
        plan.times.clear();
        plan.durations.clear();
        auto makespan = ygg::float_t { 0 };
        for (std::size_t step = 0; step < plan.labeled_succ_nodes.size(); ++step)
        {
            plan.times.push_back(schedule.times.at(m_base + step));
            plan.durations.push_back(schedule.durations.at(m_base + step));
            makespan = std::max(makespan, schedule.times.at(m_base + step));
        }
        auto accumulators = goal.accumulators();
        accumulators.total_time = makespan;
        plan.schedule_metric = evaluate_metric(StateContext<Kind>(*goal.context().task(), goal.state().unpack(), accumulators));
    }

private:
    Environment<DeterministicTag, Kind>* m_environment;
    bool m_temporal;
    urd::handle<ScheduleRecorder> m_recorder;
    std::size_t m_base = 0;
};

/// std::invalid_argument, prefixed by `what`, unless `node`'s state reaches the task's goal.
template<TaskKind Kind>
void require_goal(const NodeBuilderView<Kind>& node, std::string_view what)
{
    if (!is_dynamically_applicable(node.context().task()->task().goal(), StateContext<Kind>(*node.context().task(), node.state().unpack())))
        throw std::invalid_argument(std::string(what) + ": the plan does not reach the goal.");
}

/// The plan from `initial` through `count` known transitions, the i-th `transition(i)` (a stored transition's view, or a
/// labeled node's label),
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
    plan.labeled_succ_nodes.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        auto successor = step(environment, node, transition(i), "replay_plan");
        auto& labeled = urd::builder_of(plan.labeled_succ_nodes.emplace_back(), states.builders()) = states.insert(successor);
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
    const auto temporal = formalism::is_temporal(states.task()->task());
    return replay(environment,
                  initial,
                  actions.size(),
                  [&](std::size_t i)
                  {
                      const auto action = actions[i];
                      auto transition = urd::data<Transition> {};
                      transition.kind = temporal && formalism::is_durative(action.relation()) ? TransitionKind::START : TransitionKind::APPLY;
                      transition.binding = action.index();
                      return urd::resolve(states.insert(transition).first.index(), std::as_const(states));
                  });
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_transitions(Environment<DeterministicTag, Kind>& environment, const NodeBuilderView<Kind>& initial, std::span<const TransitionLabel<Kind>> transitions)
{
    auto& states = *environment.state_repository();
    return replay(environment, initial, transitions.size(), [&](std::size_t i) { return urd::resolve(states.insert(transitions[i]), std::as_const(states)); });
}

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_transitions(Environment<DeterministicTag, Kind>& environment, const NodeBuilderView<Kind>& initial, std::span<const TransitionChildView<Kind>> transitions)
{ return replay(environment, initial, transitions.size(), [&](std::size_t i) { return transitions[i]; }); }

template<TaskKind Kind>
void schedule_plan(Environment<DeterministicTag, Kind>& environment, PlanBuilder<DeterministicTag, Kind>& plan)
{
    if (!formalism::is_temporal(environment.successor_generator()->task()->task()))
        return;
    auto& states = *environment.state_repository();
    auto node = urd::resolve(urd::built(plan.start_node), std::as_const(states));
    auto schedule = PlanSchedule<Kind>(environment, node);
    for (const auto& labeled : plan.labeled_succ_nodes)
    {
        const auto view = urd::resolve(urd::built(labeled), std::as_const(states));
        static_cast<void>(step(environment, node, view.label(), "schedule_plan"));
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
replay_transitions(Environment<DeterministicTag, GroundTag>&, const NodeBuilderView<GroundTag>&, std::span<const TransitionChildView<GroundTag>>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_transitions(Environment<DeterministicTag, LiftedTag>&, const NodeBuilderView<LiftedTag>&, std::span<const TransitionChildView<LiftedTag>>);

}
