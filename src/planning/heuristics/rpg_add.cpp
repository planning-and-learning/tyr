// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/rpg_add.hpp"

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
struct AddRPGHeuristic<Kind>::Impl : detail::MinCostEvaluator<Impl, Kind, datalog::SumAggregation>
{
    using Base = detail::MinCostEvaluator<Impl, Kind, datalog::SumAggregation>;

    using Base::Base;
};

template<TaskKind Kind>
AddRPGHeuristic<Kind>::AddRPGHeuristic(TaskPtr<Kind> task, CostMode cost_mode, bool split_rules, bool positive_normal_form) :
    AddRPGHeuristic(RPGProgram<Kind>::create(std::move(task), cost_mode, split_rules, positive_normal_form))
{
}

template<TaskKind Kind>
AddRPGHeuristic<Kind>::AddRPGHeuristic(RPGProgramPtr<Kind> program) : m_impl(std::make_unique<Impl>(std::move(program)))
{
}

template<TaskKind Kind>
AddRPGHeuristic<Kind>::AddRPGHeuristic(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

template<TaskKind Kind>
AddRPGHeuristic<Kind>::~AddRPGHeuristic() = default;

template<TaskKind Kind>
AddRPGHeuristic<Kind>::AddRPGHeuristic(AddRPGHeuristic&&) noexcept = default;

template<TaskKind Kind>
AddRPGHeuristic<Kind>& AddRPGHeuristic<Kind>::operator=(AddRPGHeuristic&&) noexcept = default;

template<TaskKind Kind>
AddRPGHeuristicPtr<Kind> AddRPGHeuristic<Kind>::create(TaskPtr<Kind> task, CostMode cost_mode, bool split_rules, bool positive_normal_form)
{ return std::make_shared<AddRPGHeuristic<Kind>>(std::move(task), cost_mode, split_rules, positive_normal_form); }

template<TaskKind Kind>
AddRPGHeuristicPtr<Kind> AddRPGHeuristic<Kind>::create(RPGProgramPtr<Kind> program)
{ return std::make_shared<AddRPGHeuristic<Kind>>(std::move(program)); }

template<TaskKind Kind>
const Task<Kind>* AddRPGHeuristic<Kind>::task() const noexcept
{ return &m_impl->task(); }

template<TaskKind Kind>
void AddRPGHeuristic<Kind>::set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
{ m_impl->set_goal(goal); }

template<TaskKind Kind>
ygg::float_t AddRPGHeuristic<Kind>::evaluate(const StateBuilderView<Kind>& state)
{ return m_impl->evaluate(state); }

template<TaskKind Kind>
HeuristicPtr<Kind> AddRPGHeuristic<Kind>::make_worker() const
{ return HeuristicPtr<Kind>(new AddRPGHeuristic(std::make_unique<Impl>(*m_impl))); }

template<TaskKind Kind>
fmt::format_context::iterator AddRPGHeuristic<Kind>::format_statistics(fmt::format_context& ctx) const
{ return m_impl->format_statistics(ctx); }

template class AddRPGHeuristic<GroundTag>;
template class AddRPGHeuristic<LiftedTag>;

}
