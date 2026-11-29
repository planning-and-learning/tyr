// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/plans/plans.hpp"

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
#include "tyr/planning/successors/ground/successor_generator.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <span>
#include <stdexcept>
#include <urd/elements/clone.hpp>
#include <urd/elements/view.hpp>
#include <utility>

namespace tyr::planning
{

template<TaskKind Kind>
PlanBuilder<DeterministicTag, Kind>
replay_plan(Environment<DeterministicTag, Kind>& environment, const urd::data<Node<Kind>>& initial, std::span<const formalism::ActionRowView> actions)
{
    auto& generator = *environment.successor_generator();
    auto& states = *environment.state_repository();
    auto& axioms = *environment.axiom_evaluator();
    const auto temporal = generator.features().temporal;
    auto plan = PlanBuilder<DeterministicTag, Kind>();
    urd::builder_of(plan.start_node, states.builders()) = urd::clone(urd::record(urd::resolve(initial, std::as_const(states)).unpack()));
    plan.labeled_succ_nodes.reserve(actions.size());
    for (const auto action : actions)
    {
        const auto& source = urd::built(plan.labeled_succ_nodes.empty() ? plan.start_node : urd::built(plan.labeled_succ_nodes.back()).node);
        const auto source_view = urd::resolve(source, std::as_const(states));
        auto transition = urd::data<Transition> {};
        transition.kind = temporal && action.relation().temporal_part().has_value() ? TransitionKind::START : TransitionKind::APPLY;
        transition.binding = action.index();
        const auto stored = states.insert(transition).first;
        auto successor = environment.successor(source_view, stored);
        if (successor.state == nullptr)
            throw std::invalid_argument("replay_plan: an action of the plan cannot happen in the state it is applied in.");
        states.find(successor);
        axioms.extend(successor);
        if (!generator.applicable(successor))
            throw std::invalid_argument("replay_plan: an action of the plan violates an open durative action's over-all condition.");
        urd::builder_of(plan.labeled_succ_nodes.emplace_back(), states.builders()) = states.insert(successor);
    }
    // The plan reaches the goal, as a search checks it (ConjunctiveGoalStrategy).
    const auto& start = urd::built(urd::built(plan.start_node).state);
    const auto& last = urd::built(urd::built(plan.labeled_succ_nodes.empty() ? plan.start_node : urd::built(plan.labeled_succ_nodes.back()).node).state);
    auto goal = ConjunctiveGoalStrategy<Kind>(*states.task());
    if (!goal.is_dynamic_goal_satisfied(StateBuilderView<Kind>(&start, &states), StateBuilderView<Kind>(&last, &states)))
        throw std::invalid_argument("replay_plan: the plan does not reach the goal.");
    return plan;
}

template PlanBuilder<DeterministicTag, GroundTag>
replay_plan(Environment<DeterministicTag, GroundTag>&, const urd::data<Node<GroundTag>>&, std::span<const formalism::ActionRowView>);
template PlanBuilder<DeterministicTag, LiftedTag>
replay_plan(Environment<DeterministicTag, LiftedTag>&, const urd::data<Node<LiftedTag>>&, std::span<const formalism::ActionRowView>);

}
