// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/rpg_ff.hpp"

#include "ground/rpg.hpp"
#include "lifted/rpg.hpp"
#include "rpg.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/planning/programs/rpg.hpp"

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

template<TaskKind Kind>
struct FFRPGHeuristic<Kind>::Impl : detail::MinCostEvaluator<Impl, Kind, datalog::SumAggregation>
{
    using Base = detail::MinCostEvaluator<Impl, Kind, datalog::SumAggregation>;

    explicit Impl(RPGProgramPtr<Kind> program) : Base(std::move(program)) { initialize_markings(); }

    Impl(const Impl& source) : Base(source) { initialize_markings(); }

    Impl(Impl&&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl& operator=(Impl&&) = delete;
    ~Impl() = default;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
    {
        Base::set_goal(goal);
        m_relaxed_plan.clear();
        m_relaxed_plan_cost = 0;
        m_relaxed_ends.clear();
    }

    ygg::float_t evaluate(const StateBuilderView<Kind>& state)
    {
        m_relaxed_plan.clear();
        m_relaxed_plan_cost = 0;
        m_relaxed_ends.clear();
        return Base::evaluate(state);
    }

    ygg::float_t compute_result(const StateBuilderView<Kind>&)
    {
        m_predicate_markings.for_each(
            [&](auto& predicate_markings)
            {
                for (auto& markings : predicate_markings)
                    markings.clear();
            });

        this->for_each_goal_fact([&](const auto fact) { extract_relaxed_plan(fact); });
        // A binding running several times ends as often: its copies share their facts, so each goal beyond the first of
        // its ended fact counts as one more end.
        auto repeated_ends = std::size_t { 0 };
        this->for_each_added_goal(
            [&](const auto fact)
            {
                if (!extract_relaxed_plan(fact))
                    ++repeated_ends;
            });

        // Its snap-actions: the actions (a durative action's start), and the durative actions' ends, which cost 1 each.
        return m_relaxed_plan_cost + static_cast<ygg::float_t>(m_relaxed_ends.size() + repeated_ends);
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

        if (const auto witness = this->witness_of(head))
            extract_relaxed_plan(*witness);
        return true;
    }

    void extract_relaxed_plan(const datalog::WitnessAnnotation<Kind>& witness)
    {
        // A durative action's start brings its end: a plan ends what it starts (its ended fact, RunPredicates). Where the
        // evaluation stopped before deriving it (its goal reached first), the end counts without what it needs.
        if (const auto action_binding = this->action_binding(witness); action_binding && m_relaxed_plan.insert(*action_binding).second)
        {
            // The action's cost, as its rule has it.
            // ponytail: chosen for several conditional effects, it costs what it does with the first one.
            m_relaxed_plan_cost += this->rule_cost(witness);
            if (const auto ended = this->ended_fact(*action_binding))
            {
                if (this->workspace().annotations.find(ended->index()) != nullptr)
                    extract_relaxed_plan(*ended);
                else
                    m_relaxed_ends.insert(*action_binding);
            }
        }
        this->for_each_end_binding(witness, [&](const auto action_binding) { m_relaxed_ends.insert(action_binding); });

        this->for_each_witness_precondition(witness, [&](const auto precondition) { extract_relaxed_plan(precondition); });
    }

    /// The marked atoms of each predicate of kind F.
    template<typename F>
    using PredicateMarkings = urd::Sequence<urd::Set<urd::index<ygg::Row<formalism::Predicate<F>>>, urd::dense, urd::proportional_clear>>;

    datalog::MutableFamily<PredicateMarkings> m_predicate_markings;
    urd::Set<formalism::ActionRowView> m_relaxed_plan;
    datalog::Cost m_relaxed_plan_cost { 0 };
    urd::Set<formalism::ActionRowView> m_relaxed_ends;  ///< The durative actions whose end it applies.
};

template<TaskKind Kind>
FFRPGHeuristic<Kind>::FFRPGHeuristic(TaskPtr<Kind> task, CostMode cost_mode, bool split_rules, bool positive_normal_form) :
    FFRPGHeuristic(RPGProgram<Kind>::create(std::move(task), cost_mode, split_rules, positive_normal_form))
{
}

template<TaskKind Kind>
FFRPGHeuristic<Kind>::FFRPGHeuristic(RPGProgramPtr<Kind> program) : m_impl(std::make_unique<Impl>(std::move(program)))
{
}

template<TaskKind Kind>
FFRPGHeuristic<Kind>::FFRPGHeuristic(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

template<TaskKind Kind>
FFRPGHeuristic<Kind>::~FFRPGHeuristic() = default;

template<TaskKind Kind>
FFRPGHeuristic<Kind>::FFRPGHeuristic(FFRPGHeuristic&&) noexcept = default;

template<TaskKind Kind>
FFRPGHeuristic<Kind>& FFRPGHeuristic<Kind>::operator=(FFRPGHeuristic&&) noexcept = default;

template<TaskKind Kind>
FFRPGHeuristicPtr<Kind> FFRPGHeuristic<Kind>::create(TaskPtr<Kind> task, CostMode cost_mode, bool split_rules, bool positive_normal_form)
{ return std::make_shared<FFRPGHeuristic<Kind>>(std::move(task), cost_mode, split_rules, positive_normal_form); }

template<TaskKind Kind>
FFRPGHeuristicPtr<Kind> FFRPGHeuristic<Kind>::create(RPGProgramPtr<Kind> program)
{ return std::make_shared<FFRPGHeuristic<Kind>>(std::move(program)); }

template<TaskKind Kind>
const Task<Kind>* FFRPGHeuristic<Kind>::task() const noexcept
{ return &m_impl->task(); }

template<TaskKind Kind>
void FFRPGHeuristic<Kind>::set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
{ m_impl->set_goal(goal); }

template<TaskKind Kind>
ygg::float_t FFRPGHeuristic<Kind>::evaluate(const StateBuilderView<Kind>& state)
{ return m_impl->evaluate(state); }

template<TaskKind Kind>
HeuristicPtr<Kind> FFRPGHeuristic<Kind>::make_worker() const
{ return HeuristicPtr<Kind>(new FFRPGHeuristic(std::make_unique<Impl>(*m_impl))); }

template<TaskKind Kind>
const urd::Set<formalism::ActionRowView>* FFRPGHeuristic<Kind>::relaxed_plan() const
{ return &m_impl->relaxed_plan(); }

template<TaskKind Kind>
fmt::format_context::iterator FFRPGHeuristic<Kind>::format_statistics(fmt::format_context& ctx) const
{ return m_impl->format_statistics(ctx); }

template<TaskKind Kind>
void FFRPGHeuristic<Kind>::absorb_statistics(const Heuristic<Kind>& worker)
{
    assert(dynamic_cast<const FFRPGHeuristic*>(&worker));
    m_impl->absorb_statistics(*static_cast<const FFRPGHeuristic&>(worker).m_impl);
}

template class FFRPGHeuristic<GroundTag>;
template class FFRPGHeuristic<LiftedTag>;

}
