// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/landmark_count.hpp"

#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/state_view.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <limits>
#include <utility>
#include <variant>

namespace tyr::planning
{
namespace
{

/// Whether the goal has the literal as a condition. A fact of no atom falsifies all atoms of its variable.
bool requires_literal(formalism::ConjunctiveConditionView<GroundTag> goal, formalism::LiteralView<GroundTag, formalism::FluentTag> literal)
{
    const auto is_it = [&](const auto atom) { return atom.index() == literal.atom().index(); };
    const auto has_it = [&](const auto fact) { return fact.atom() && is_it(*fact.atom()); };
    if (literal.polarity())
        return std::ranges::any_of(goal.facts(formalism::PositiveTag {}), has_it);
    return std::ranges::any_of(goal.facts(formalism::NegativeTag {}), has_it)
           || std::ranges::any_of(goal.facts(formalism::PositiveTag {}),
                                  [&](const auto fact) { return !fact.atom() && std::ranges::any_of(fact.variable().atoms(), is_it); });
}

bool requires_literal(formalism::ConjunctiveConditionView<GroundTag> goal, formalism::LiteralView<GroundTag, formalism::DerivedTag> literal)
{
    return std::ranges::any_of(goal.literals(formalism::DerivedTag {}),
                               [&](const auto other) { return other.atom().index() == literal.atom().index() && other.polarity() == literal.polarity(); });
}

}

template<TaskKind Kind>
LandmarkCountHeuristic<Kind>::LandmarkCountHeuristic(TaskPtr<Kind> task, bool positive_normal_form) :
    LandmarkCountHeuristic(RPGProgram<Kind>::create(std::move(task), CostMode::UNIT, true, positive_normal_form))
{
}

template<TaskKind Kind>
LandmarkCountHeuristic<Kind>::LandmarkCountHeuristic(RPGProgramPtr<Kind> program) : m_program(std::move(program))
{
}

template<TaskKind Kind>
LandmarkCountHeuristicPtr<Kind> LandmarkCountHeuristic<Kind>::create(TaskPtr<Kind> task, bool positive_normal_form)
{ return std::make_shared<LandmarkCountHeuristic<Kind>>(std::move(task), positive_normal_form); }

template<TaskKind Kind>
LandmarkCountHeuristicPtr<Kind> LandmarkCountHeuristic<Kind>::create(RPGProgramPtr<Kind> program)
{ return std::make_shared<LandmarkCountHeuristic<Kind>>(std::move(program)); }

template<TaskKind Kind>
const Task<Kind>* LandmarkCountHeuristic<Kind>::task() const noexcept
{ return m_program->task().get(); }

template<TaskKind Kind>
void LandmarkCountHeuristic<Kind>::set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
{ m_goal = goal; }

template<TaskKind Kind>
ygg::float_t LandmarkCountHeuristic<Kind>::evaluate(const StateBuilderView<Kind>& state)
{
    m_reached.clear();
    m_goal_landmarks.clear();
    auto graph = compute_fact_landmarks<Kind>(m_program, state, m_goal);
    if (!graph)
        return std::numeric_limits<ygg::float_t>::infinity();
    m_graph = std::move(*graph);
    const auto goal = m_goal.value_or(m_program->task()->task().goal());
    for (const auto landmark : m_graph.vertices())
        if (std::visit([&](const auto& literal) { return requires_literal(goal, literal); }, m_graph.vertex_value(landmark)))
            m_goal_landmarks.insert(landmark);
    return count(state, {});
}

template<TaskKind Kind>
ygg::float_t LandmarkCountHeuristic<Kind>::evaluate_from(const StateView<Kind>& parent, const StateBuilderView<Kind>& state)
{ return count(state, m_reached.at(parent.index())); }

template<TaskKind Kind>
ygg::float_t LandmarkCountHeuristic<Kind>::count(const StateBuilderView<Kind>& state, Landmarks reached)
{
    auto result = ygg::float_t { 0 };
    auto missing = Landmarks {};
    for (const auto landmark : m_graph.vertices())
        if (std::visit([&](const auto& literal) { return state.test(literal.atom()) == literal.polarity(); }, m_graph.vertex_value(landmark)))
            reached.insert(landmark);
        else
            missing.insert(landmark);
    const auto is_reached = [&](ygg::uint_t landmark) { return reached.contains(landmark); };
    for (const auto landmark : missing)
        if (!is_reached(landmark) || m_goal_landmarks.contains(landmark) || !std::ranges::all_of(m_graph.neighbours(landmark), is_reached))
            ++result;
    m_reached.try_emplace(state.pack().index(), std::move(reached));
    return result;
}

template<TaskKind Kind>
HeuristicPtr<Kind> LandmarkCountHeuristic<Kind>::make_worker() const
{ return nullptr; }

template class LandmarkCountHeuristic<LiftedTag>;
template class LandmarkCountHeuristic<GroundTag>;

}
