// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/rpg_max.hpp"

#include "ground/rpg.hpp"
#include "lifted/rpg.hpp"
#include "rpg.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/planning/programs/rpg.hpp"

#include <utility>

namespace tyr::planning
{

template<TaskKind Kind>
struct MaxRPGHeuristic<Kind>::Impl : detail::MinCostEvaluator<Impl, Kind, datalog::MaxAggregation>
{
    using Base = detail::MinCostEvaluator<Impl, Kind, datalog::MaxAggregation>;

    using Base::Base;
};

template<TaskKind Kind>
MaxRPGHeuristic<Kind>::MaxRPGHeuristic(TaskPtr<Kind> task, CostMode cost_mode, bool split_rules, bool positive_normal_form) :
    MaxRPGHeuristic(RPGProgram<Kind>::create(std::move(task), cost_mode, split_rules, positive_normal_form))
{
}

template<TaskKind Kind>
MaxRPGHeuristic<Kind>::MaxRPGHeuristic(RPGProgramPtr<Kind> program) : m_impl(std::make_unique<Impl>(std::move(program)))
{
}

template<TaskKind Kind>
MaxRPGHeuristic<Kind>::MaxRPGHeuristic(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

template<TaskKind Kind>
MaxRPGHeuristic<Kind>::~MaxRPGHeuristic() = default;

template<TaskKind Kind>
MaxRPGHeuristic<Kind>::MaxRPGHeuristic(MaxRPGHeuristic&&) noexcept = default;

template<TaskKind Kind>
MaxRPGHeuristic<Kind>& MaxRPGHeuristic<Kind>::operator=(MaxRPGHeuristic&&) noexcept = default;

template<TaskKind Kind>
MaxRPGHeuristicPtr<Kind> MaxRPGHeuristic<Kind>::create(TaskPtr<Kind> task, CostMode cost_mode, bool split_rules, bool positive_normal_form)
{ return std::make_shared<MaxRPGHeuristic<Kind>>(std::move(task), cost_mode, split_rules, positive_normal_form); }

template<TaskKind Kind>
MaxRPGHeuristicPtr<Kind> MaxRPGHeuristic<Kind>::create(RPGProgramPtr<Kind> program)
{ return std::make_shared<MaxRPGHeuristic<Kind>>(std::move(program)); }

template<TaskKind Kind>
const Task<Kind>* MaxRPGHeuristic<Kind>::task() const noexcept
{ return &m_impl->task(); }

template<TaskKind Kind>
void MaxRPGHeuristic<Kind>::set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
{ m_impl->set_goal(goal); }

template<TaskKind Kind>
ygg::float_t MaxRPGHeuristic<Kind>::evaluate(const StateBuilderView<Kind>& state)
{ return m_impl->evaluate(state); }

template<TaskKind Kind>
HeuristicPtr<Kind> MaxRPGHeuristic<Kind>::make_worker() const
{ return HeuristicPtr<Kind>(new MaxRPGHeuristic(std::make_unique<Impl>(*m_impl))); }

template<TaskKind Kind>
fmt::format_context::iterator MaxRPGHeuristic<Kind>::format_statistics(fmt::format_context& ctx) const
{ return m_impl->format_statistics(ctx); }

template class MaxRPGHeuristic<GroundTag>;
template class MaxRPGHeuristic<LiftedTag>;

}
