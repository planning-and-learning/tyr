// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/policies/termination.hpp"

#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"

#include <boost/mp11.hpp>
#include <cassert>
#include <limits>
#include <stdexcept>

namespace tyr::datalog
{

static_assert(TerminationPolicyConcept<NoTerminationPolicy>);
static_assert(TerminationPolicyConcept<TerminationPolicy<SumAggregation>>);
static_assert(TerminationPolicyConcept<TerminationPolicy<MaxAggregation>>);

template<typename AggregationFunction>
void TerminationPolicy<AggregationFunction>::set_goals(formalism::RuleBodyView<GroundTag> goals_)
{
    boost::mp11::mp_for_each<MutableTags>(
        [&]<typename F>(F)
        {
            for (const auto literal : goals_.template literals<F>())
                if (!literal.polarity())
                    throw std::invalid_argument("TerminationPolicy requires positive fluent and derived goals");
        });

    clear();
    goals = goals_;
}

template<typename AggregationFunction>
bool TerminationPolicy<AggregationFunction>::check(const FactSets& fact_sets) const
{
    if (!goals)
        return false;

    return is_applicable(*goals, fact_sets);
}

template<typename AggregationFunction>
bool TerminationPolicy<AggregationFunction>::should_terminate(const FactSets& fact_sets) const
{ return early_termination && check(fact_sets); }

template<typename AggregationFunction>
template<TaskKind Kind>
Cost TerminationPolicy<AggregationFunction>::total_cost(const FactSets&, const PredicateAnnotations<Kind>& annotations) const
{
    if (!goals)
        return AggregationFunction::identity();

    auto total = AggregationFunction::identity();
    auto reachable = true;
    boost::mp11::mp_for_each<MutableTags>(
        [&]<typename F>(F)
        {
            for (const auto literal : goals->template literals<F>())
            {
                if (!reachable)
                    return;
                const auto* annotation = annotations.find(literal.atom().row().index());
                assert(annotation);
                if (!annotation || cost(*annotation) == std::numeric_limits<Cost>::max())
                {
                    reachable = false;
                    return;
                }
                total = agg(total, cost(*annotation));
            }
        });

    return reachable ? total : std::numeric_limits<Cost>::max();
}

template<typename AggregationFunction>
void TerminationPolicy<AggregationFunction>::reset() noexcept
{
}

template<typename AggregationFunction>
void TerminationPolicy<AggregationFunction>::clear() noexcept
{
    goals = std::nullopt;
    reset();
}

template class TerminationPolicy<SumAggregation>;
template class TerminationPolicy<MaxAggregation>;
template Cost TerminationPolicy<SumAggregation>::total_cost(const FactSets&, const PredicateAnnotations<GroundTag>&) const;
template Cost TerminationPolicy<SumAggregation>::total_cost(const FactSets&, const PredicateAnnotations<LiftedTag>&) const;
template Cost TerminationPolicy<MaxAggregation>::total_cost(const FactSets&, const PredicateAnnotations<GroundTag>&) const;
template Cost TerminationPolicy<MaxAggregation>::total_cost(const FactSets&, const PredicateAnnotations<LiftedTag>&) const;

}
