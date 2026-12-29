// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/goal_count.hpp"

#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/unextended_state_view.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

namespace tyr::planning
{

template<TaskKind Kind>
GoalCountHeuristic<Kind>::GoalCountHeuristic(std::shared_ptr<const Task<Kind>> task) : m_task(std::move(task)), m_goal(m_task->task().goal())
{
}

template<TaskKind Kind>
std::shared_ptr<GoalCountHeuristic<Kind>> GoalCountHeuristic<Kind>::create(std::shared_ptr<const Task<Kind>> task)
{ return std::make_shared<GoalCountHeuristic<Kind>>(std::move(task)); }

template<TaskKind Kind>
const Task<Kind>* GoalCountHeuristic<Kind>::task() const noexcept
{ return m_task.get(); }

template<TaskKind Kind>
void GoalCountHeuristic<Kind>::set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
{ m_goal = goal; }

template<TaskKind Kind>
ygg::float_t GoalCountHeuristic<Kind>::evaluate(const ExtendedStateBuilderView<Kind>& state)
{
    auto unsat_counter = ygg::float_t { 0 };

    auto state_context = ExtendedStateContext<Kind> { *m_task, state };

    for (const auto fact : m_goal.facts(formalism::PositiveTag {}))
    {
        if (!is_applicable<formalism::PositiveTag>(fact, state_context))
            ++unsat_counter;
    }

    for (const auto fact : m_goal.facts(formalism::NegativeTag {}))
    {
        if (!is_applicable<formalism::NegativeTag>(fact, state_context))
            ++unsat_counter;
    }

    for (const auto fact : m_goal.literals(formalism::DerivedTag {}))
    {
        if (!is_applicable(fact, state_context))
            ++unsat_counter;
    }

    for (const auto numeric_constraint : m_goal.numeric_constraints())
    {
        if (!is_applicable(numeric_constraint, state_context))
            ++unsat_counter;
    }

    return unsat_counter;
}

template<TaskKind Kind>
HeuristicPtr<Kind> GoalCountHeuristic<Kind>::make_worker() const
{
    auto worker = create(m_task);
    worker->m_goal = m_goal;
    return worker;
}

template class GoalCountHeuristic<LiftedTag>;
template class GoalCountHeuristic<GroundTag>;

}
