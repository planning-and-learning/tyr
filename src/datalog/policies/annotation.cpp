// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/policies/annotation.hpp"

#include "tyr/datalog/policies/annotation_concepts.hpp"

#include <algorithm>
#include <utility>

namespace tyr::datalog
{

template<TaskKind Kind, AggregationFunctionConcept AggregationFunction>
void MinCostAnnotationWithAchieversPolicy<Kind, AggregationFunction>::clear_achievers() noexcept
{ m_achievers.clear(); }

template<TaskKind Kind, AggregationFunctionConcept AggregationFunction>
template<formalism::FactKind F>
const typename MinCostAnnotationWithAchieversPolicy<Kind, AggregationFunction>::Achievers*
MinCostAnnotationWithAchieversPolicy<Kind, AggregationFunction>::find_achievers(formalism::PredicateRowKey<F> head) const noexcept
{
    const auto* entry = m_achievers.get(F {}).find(head);
    return entry ? &entry->achievers : nullptr;
}

template<TaskKind Kind, AggregationFunctionConcept AggregationFunction>
template<formalism::FactKind F>
void MinCostAnnotationWithAchieversPolicy<Kind, AggregationFunction>::record_achiever(formalism::PredicateRowKey<F> head, PredicateWitness witness)
{
    m_achievers.get(F {}).update(head,
                                 [&](auto& entry, bool initialized)
                                 {
                                     if (!initialized)
                                     {
                                         entry.achievers.clear();
                                         entry.indices.clear();
                                     }

                                     const auto [it, inserted] = entry.indices.try_emplace(witness.rule_key(), entry.achievers.size());
                                     if (inserted)
                                         entry.achievers.push_back(std::move(witness));
                                     else if (witness.cost() < entry.achievers[it->second].cost())
                                         entry.achievers[it->second] = std::move(witness);
                                 });
}

static_assert(AnnotationPolicyConcept<NoAnnotationPolicy, GroundTag>);
static_assert(AnnotationPolicyConcept<NoAnnotationPolicy, LiftedTag>);
static_assert(AnnotationPolicyConcept<MinCostAnnotationPolicy<SumAggregation>, GroundTag>);
static_assert(AnnotationPolicyConcept<MinCostAnnotationPolicy<SumAggregation>, LiftedTag>);
static_assert(AnnotationPolicyConcept<MinCostAnnotationPolicy<MaxAggregation>, GroundTag>);
static_assert(AnnotationPolicyConcept<MinCostAnnotationPolicy<MaxAggregation>, LiftedTag>);
static_assert(AnnotationPolicyConcept<MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>, GroundTag>);
static_assert(AnnotationPolicyConcept<MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>, LiftedTag>);

template class MinCostAnnotationPolicy<SumAggregation>;
template class MinCostAnnotationPolicy<MaxAggregation>;
template class MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>;
template class MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>;
template const MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>::Achievers*
    MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>::find_achievers(formalism::PredicateRowKey<formalism::FluentTag>) const noexcept;
template const MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>::Achievers*
    MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>::find_achievers(formalism::PredicateRowKey<formalism::DerivedTag>) const noexcept;
template const MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>::Achievers*
    MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>::find_achievers(formalism::PredicateRowKey<formalism::FluentTag>) const noexcept;
template const MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>::Achievers*
    MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>::find_achievers(formalism::PredicateRowKey<formalism::DerivedTag>) const noexcept;
template void MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>::record_achiever(formalism::PredicateRowKey<formalism::FluentTag>,
                                                                                               WitnessAnnotation<GroundTag>);
template void MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>::record_achiever(formalism::PredicateRowKey<formalism::DerivedTag>,
                                                                                               WitnessAnnotation<GroundTag>);
template void MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>::record_achiever(formalism::PredicateRowKey<formalism::FluentTag>,
                                                                                               WitnessAnnotation<LiftedTag>);
template void MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>::record_achiever(formalism::PredicateRowKey<formalism::DerivedTag>,
                                                                                               WitnessAnnotation<LiftedTag>);

}
