// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/rpg_ff.hpp"

#include "ground/rpg.hpp"
#include "lifted/rpg.hpp"
#include "rpg.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/termination.hpp"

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
struct FFRPGHeuristic<Kind, V>::Impl : detail::RPGEvaluator<Impl, Kind, datalog::MinCostAnnotationPolicy<datalog::SumAggregation>, datalog::TerminationPolicy>
{
    using Base = detail::RPGEvaluator<Impl, Kind, datalog::MinCostAnnotationPolicy<datalog::SumAggregation>, datalog::TerminationPolicy>;

    Impl(TaskPtr<Kind> task, CostMode cost_mode, bool split_rules, bool positive_normal_form) :
        Base(std::move(task), cost_mode, split_rules, positive_normal_form)
    { initialize_markings(); }

    Impl(const Impl& source) : Base(source) { initialize_markings(); }

    Impl(Impl&&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl& operator=(Impl&&) = delete;
    ~Impl() = default;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
    {
        Base::set_goal(goal);
        m_relaxed_plan.clear();
        m_relaxed_ends.clear();
    }

    ygg::float_t evaluate(const V& state)
    {
        m_relaxed_plan.clear();
        m_relaxed_ends.clear();
        return Base::evaluate(state);
    }

    ygg::float_t compute_result(const V&)
    {
        m_predicate_markings.for_each(
            [&](auto& predicate_markings)
            {
                for (auto& markings : predicate_markings)
                    markings.clear();
            });

        if (const auto& goal = this->goal())
        {
            boost::mp11::mp_for_each<datalog::MutableTags>(
                [&](auto kind)
                {
                    for (const auto literal : goal->literals(kind))
                    {
                        assert(literal.polarity());
                        extract_relaxed_plan(literal.atom().row());
                    }
                });
        }
        // A binding running several times ends as often: its copies share their facts, so each goal beyond the first of
        // its ended fact counts as one more end.
        auto repeated_ends = std::size_t { 0 };
        this->for_each_added_goal(
            [&](const auto fact)
            {
                if (!extract_relaxed_plan(fact))
                    ++repeated_ends;
            });

        // Its snap-actions: the actions (a durative action's start), and the durative actions' ends.
        return static_cast<ygg::float_t>(m_relaxed_plan.size() + m_relaxed_ends.size() + repeated_ends);
    }

    [[nodiscard]] const auto& relaxed_plan() const noexcept { return m_relaxed_plan; }

private:
    /// One marking per predicate of each mutable kind: the fluent atoms and the derived ones (projections of split rules).
    void initialize_markings()
    {
        m_predicate_markings.for_each_tag([&](auto kind, auto& predicate_markings)
                                          { predicate_markings.resize(this->workspace().facts.fact_sets.get(kind).predicate.size()); });
    }

    /// Marks `head` and extracts what achieves it; false if it was marked already.
    template<formalism::FactKind F>
    bool extract_relaxed_plan(formalism::PredicateRowView<F> head)
    {
        auto& markings = m_predicate_markings.get(F {});
        assert(head.index().template get<formalism::Predicate<F>>().value < markings.size());
        if (!markings[head.index().template get<formalism::Predicate<F>>().value].insert(head.index().template get<ygg::Row<formalism::Predicate<F>>>()).second)
            return false;

        const auto* annotation = this->workspace().annotations.find(head.index());
        if (annotation)
            if (const auto* witness = std::get_if<datalog::WitnessAnnotation<Kind>>(annotation))
                extract_relaxed_plan(*witness);
        return true;
    }

    void extract_relaxed_plan(const datalog::WitnessAnnotation<Kind>& witness)
    {
        // A durative action's start brings its end: a plan ends what it starts (its ended fact, RunPredicates). Where the
        // evaluation stopped before deriving it (its goal reached first), the end counts without what it needs.
        if (const auto action_binding = this->action_binding(witness); action_binding && m_relaxed_plan.insert(*action_binding).second)
            if (const auto ended = this->ended_fact(*action_binding))
            {
                if (this->workspace().annotations.find(ended->index()) != nullptr)
                    extract_relaxed_plan(*ended);
                else
                    m_relaxed_ends.insert(*action_binding);
            }
        this->for_each_end_binding(witness, [&](const auto action_binding) { m_relaxed_ends.insert(action_binding); });

        this->for_each_witness_precondition(witness, [&](const auto precondition) { extract_relaxed_plan(precondition); });
    }

    /// The marked atoms of each predicate of kind F.
    template<typename F>
    using PredicateMarkings = urd::Sequence<urd::Set<urd::index<ygg::Row<formalism::Predicate<F>>>, urd::dense, urd::proportional_clear>>;

    datalog::MutableFamily<PredicateMarkings> m_predicate_markings;
    urd::Set<formalism::ActionRowView> m_relaxed_plan;
    urd::Set<formalism::ActionRowView> m_relaxed_ends;  ///< The durative actions whose end it applies.
};

template<TaskKind Kind, typename V>
FFRPGHeuristic<Kind, V>::FFRPGHeuristic(TaskPtr<Kind> task, CostMode cost_mode, bool split_rules, bool positive_normal_form) :
    m_impl(std::make_unique<Impl>(std::move(task), cost_mode, split_rules, positive_normal_form))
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
FFRPGHeuristicPtr<Kind, V> FFRPGHeuristic<Kind, V>::create(TaskPtr<Kind> task, CostMode cost_mode, bool split_rules, bool positive_normal_form)
{ return std::make_shared<FFRPGHeuristic<Kind, V>>(std::move(task), cost_mode, split_rules, positive_normal_form); }

template<TaskKind Kind, typename V>
const Task<Kind>* FFRPGHeuristic<Kind, V>::task() const noexcept
{ return &m_impl->task(); }

template<TaskKind Kind, typename V>
void FFRPGHeuristic<Kind, V>::set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
{ m_impl->set_goal(goal); }

template<TaskKind Kind, typename V>
ygg::float_t FFRPGHeuristic<Kind, V>::evaluate(const V& state)
{ return m_impl->evaluate(state); }

template<TaskKind Kind, typename V>
HeuristicPtr<Kind, V> FFRPGHeuristic<Kind, V>::make_worker() const
{ return HeuristicPtr<Kind, V>(new FFRPGHeuristic(std::make_unique<Impl>(*m_impl))); }

template<TaskKind Kind, typename V>
const urd::Set<formalism::ActionRowView>* FFRPGHeuristic<Kind, V>::relaxed_plan() const
{ return &m_impl->relaxed_plan(); }

template<TaskKind Kind, typename V>
fmt::format_context::iterator FFRPGHeuristic<Kind, V>::format_statistics(fmt::format_context& ctx) const
{ return m_impl->format_statistics(ctx); }

template<TaskKind Kind, typename V>
void FFRPGHeuristic<Kind, V>::absorb_statistics(const Heuristic<Kind, V>& worker)
{
    assert(dynamic_cast<const FFRPGHeuristic*>(&worker));
    m_impl->absorb_statistics(*static_cast<const FFRPGHeuristic&>(worker).m_impl);
}

template class FFRPGHeuristic<GroundTag>;
template class FFRPGHeuristic<LiftedTag>;

}
