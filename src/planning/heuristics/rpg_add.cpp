// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/rpg_add.hpp"

#include "ground/rpg.hpp"
#include "lifted/rpg.hpp"
#include "rpg.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/planning/handles.hpp"

#include <utility>

namespace tyr::planning
{

template<TaskKind Kind, typename V>
struct AddRPGHeuristic<Kind, V>::Impl :
    detail::RPGEvaluator<Impl, Kind, datalog::MinCostAnnotationPolicy<datalog::SumAggregation>, datalog::TerminationPolicy<datalog::SumAggregation>>
{
    using Base =
        detail::RPGEvaluator<Impl, Kind, datalog::MinCostAnnotationPolicy<datalog::SumAggregation>, datalog::TerminationPolicy<datalog::SumAggregation>>;

    using Base::Base;
};

template<TaskKind Kind, typename V>
AddRPGHeuristic<Kind, V>::AddRPGHeuristic(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode, bool split_rules) :
    m_impl(std::make_unique<Impl>(handled<AddRPGHeuristic>(std::move(task)), std::move(execution_context), cost_mode, split_rules))
{
}

template<TaskKind Kind, typename V>
AddRPGHeuristic<Kind, V>::AddRPGHeuristic(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

template<TaskKind Kind, typename V>
AddRPGHeuristic<Kind, V>::~AddRPGHeuristic() = default;

template<TaskKind Kind, typename V>
AddRPGHeuristic<Kind, V>::AddRPGHeuristic(AddRPGHeuristic&&) noexcept = default;

template<TaskKind Kind, typename V>
AddRPGHeuristic<Kind, V>& AddRPGHeuristic<Kind, V>::operator=(AddRPGHeuristic&&) noexcept = default;

template<TaskKind Kind, typename V>
AddRPGHeuristicPtr<Kind, V>
AddRPGHeuristic<Kind, V>::create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode, bool split_rules)
{ return std::make_shared<AddRPGHeuristic<Kind, V>>(std::move(task), std::move(execution_context), cost_mode, split_rules); }

template<TaskKind Kind, typename V>
void AddRPGHeuristic<Kind, V>::set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
{ m_impl->set_goal(goal); }

template<TaskKind Kind, typename V>
ygg::float_t AddRPGHeuristic<Kind, V>::evaluate(const V& state)
{ return m_impl->evaluate(state); }

template<TaskKind Kind, typename V>
HeuristicPtr<Kind, V> AddRPGHeuristic<Kind, V>::make_worker(ygg::ExecutionContextPtr execution_context) const
{ return HeuristicPtr<Kind, V>(new AddRPGHeuristic(std::make_unique<Impl>(*m_impl, std::move(execution_context)))); }

template<TaskKind Kind, typename V>
void AddRPGHeuristic<Kind, V>::print_summary(size_t verbosity) const
{ m_impl->print_summary(verbosity); }

template class AddRPGHeuristic<GroundTag>;
template class AddRPGHeuristic<LiftedTag>;

}
