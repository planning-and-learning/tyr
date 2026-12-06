// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/rpg_ff.hpp"

#include "ground/rpg.hpp"
#include "lifted/rpg.hpp"
#include "rpg.hpp"
#include "tyr/planning/handles.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/termination.hpp"

#include <boost/mp11.hpp>
#include <cassert>
#include <tuple>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

template<TaskKind Kind, typename V>
struct FFRPGHeuristic<Kind, V>::Impl :
    detail::RPGEvaluator<Impl, Kind, datalog::MinCostAnnotationPolicy<datalog::SumAggregation>, datalog::TerminationPolicy<datalog::SumAggregation>>
{
    using Base =
        detail::RPGEvaluator<Impl, Kind, datalog::MinCostAnnotationPolicy<datalog::SumAggregation>, datalog::TerminationPolicy<datalog::SumAggregation>>;

    Impl(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode, bool split_rules) :
        Base(std::move(task), std::move(execution_context), cost_mode, split_rules)
    { initialize_markings(); }

    Impl(const Impl& source, ygg::ExecutionContextPtr execution_context) : Base(source, std::move(execution_context)) { initialize_markings(); }

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
    {
        Base::set_goal(goal);
        m_relaxed_plan.clear();
    }

    ygg::float_t evaluate(const V& state)
    {
        m_relaxed_plan.clear();
        return Base::evaluate(state);
    }

    ygg::float_t compute_result(const V&)
    {
        boost::mp11::mp_for_each<datalog::MutableTags>(
            [&]<typename F>(F)
            {
                for (auto& markings : m_predicate_markings.template get<F>())
                    markings.clear();
            });

        if (const auto& goal = this->workspace().tp.goal())
        {
            for (const auto literal : goal->template literals<formalism::FluentTag>())
            {
                assert(literal.polarity());
                extract_relaxed_plan(literal.atom().row());
            }
        }

        return static_cast<ygg::float_t>(m_relaxed_plan.size());
    }

    [[nodiscard]] const auto& relaxed_plan() const noexcept { return m_relaxed_plan; }

private:
    /// One marking per predicate of each mutable kind: the fluent atoms and the derived ones (projections of split rules).
    void initialize_markings()
    {
        boost::mp11::mp_for_each<datalog::MutableTags>(
            [&]<typename F>(F) { m_predicate_markings.template get<F>().resize(this->workspace().facts.fact_sets.template get<F>().predicate.size()); });
    }

    template<formalism::FactKind F>
    void extract_relaxed_plan(formalism::PredicateRowView<F> head)
    {
        auto& markings = m_predicate_markings.template get<F>();
        assert(static_cast<ygg::uint_t>(head.index().template get<formalism::Predicate<F>>().value) < markings.size());
        if (!markings[static_cast<ygg::uint_t>(head.index().template get<formalism::Predicate<F>>().value)]
                 .insert(head.index().template get<ygg::Row<formalism::Predicate<F>>>())
                 .second)
            return;

        const auto* annotation = this->workspace().annotations.find(head.index());
        if (!annotation)
            return;

        const auto* witness = std::get_if<datalog::WitnessAnnotation<Kind>>(annotation);
        if (witness)
            extract_relaxed_plan(*witness);
    }

    void extract_relaxed_plan(const datalog::WitnessAnnotation<Kind>& witness)
    {
        if (const auto action_binding = this->action_binding(witness))
            m_relaxed_plan.insert(*action_binding);

        this->for_each_witness_precondition(witness, [&](const auto precondition) { extract_relaxed_plan(precondition); });
    }

    /// The marked atoms of each predicate of kind F.
    template<typename F>
    using PredicateMarkings =
        urd::Store<urd::sequence<urd::Store<urd::set<urd::index<ygg::Row<formalism::Predicate<F>>>>, urd::dense, urd::proportional_clear>>>;

    datalog::MutableFamily<PredicateMarkings> m_predicate_markings;
    urd::Store<urd::set<formalism::ActionRowView>> m_relaxed_plan;
};

template<TaskKind Kind, typename V>
FFRPGHeuristic<Kind, V>::FFRPGHeuristic(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode, bool split_rules) :
    m_impl(std::make_unique<Impl>(handled<FFRPGHeuristic>(std::move(task)), std::move(execution_context), cost_mode, split_rules))
{
}

template<TaskKind Kind, typename V>
FFRPGHeuristic<Kind, V>::FFRPGHeuristic(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

template<TaskKind Kind, typename V>
FFRPGHeuristic<Kind, V>::~FFRPGHeuristic() = default;

template<TaskKind Kind, typename V>
FFRPGHeuristic<Kind, V>::FFRPGHeuristic(FFRPGHeuristic&&) noexcept = default;

template<TaskKind Kind, typename V>
FFRPGHeuristic<Kind, V>& FFRPGHeuristic<Kind, V>::operator=(FFRPGHeuristic&&) noexcept = default;

template<TaskKind Kind, typename V>
FFRPGHeuristicPtr<Kind, V> FFRPGHeuristic<Kind, V>::create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode, bool split_rules)
{ return std::make_shared<FFRPGHeuristic<Kind, V>>(std::move(task), std::move(execution_context), cost_mode, split_rules); }

template<TaskKind Kind, typename V>
void FFRPGHeuristic<Kind, V>::set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
{ m_impl->set_goal(goal); }

template<TaskKind Kind, typename V>
ygg::float_t FFRPGHeuristic<Kind, V>::evaluate(const V& state)
{ return m_impl->evaluate(state); }

template<TaskKind Kind, typename V>
HeuristicPtr<Kind, V> FFRPGHeuristic<Kind, V>::make_worker(ygg::ExecutionContextPtr execution_context) const
{ return HeuristicPtr<Kind, V>(new FFRPGHeuristic(std::make_unique<Impl>(*m_impl, std::move(execution_context)))); }

template<TaskKind Kind, typename V>
const urd::Store<urd::set<formalism::ActionRowView>>* FFRPGHeuristic<Kind, V>::relaxed_plan() const
{ return &m_impl->relaxed_plan(); }

template<TaskKind Kind, typename V>
void FFRPGHeuristic<Kind, V>::print_summary(size_t verbosity) const
{ m_impl->print_summary(verbosity); }

template<TaskKind Kind, typename V>
void FFRPGHeuristic<Kind, V>::absorb_statistics(const Heuristic<Kind, V>& worker)
{
    assert(dynamic_cast<const FFRPGHeuristic*>(&worker));
    m_impl->absorb_statistics(*static_cast<const FFRPGHeuristic&>(worker).m_impl);
}

template class FFRPGHeuristic<GroundTag>;
template class FFRPGHeuristic<LiftedTag>;

}
