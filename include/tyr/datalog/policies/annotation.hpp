// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_POLICIES_ANNOTATION_HPP_
#define TYR_DATALOG_POLICIES_ANNOTATION_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <concepts>
#include <cstddef>
#include <optional>
#include <urd/kinds.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::datalog
{

/// Zero-cost conservative reachability: solvers ignore annotation-only metric effects and cost credits.
class NoAnnotationPolicy
{
public:
    static constexpr bool stores_annotations = false;
    static constexpr bool records_propositional_achievers = false;

    template<TaskKind Kind, formalism::FactKind F>
    void initialize_annotation(formalism::PredicateRowKey<F>, PredicateAnnotations<Kind>&) const noexcept
    {
    }

    void clear_achievers() noexcept {}
};

/// Keyless: its member templates take the witnesses and annotations of either engine (Kind), and the heads of any
/// mutable fact kind (F), so one policy type serves both; only MinCostAnnotationWithAchieversPolicy stores rule keys and
/// so names its engine.
template<AggregationFunctionConcept AggregationFunction>
class MinCostAnnotationPolicy
{
public:
    using Aggregation = AggregationFunction;

    static constexpr bool stores_annotations = true;
    static constexpr bool records_propositional_achievers = false;

    template<TaskKind Kind, formalism::FactKind F>
    void initialize_annotation(formalism::PredicateRowKey<F> head, PredicateAnnotations<Kind>& annotations) const
    { annotations.insert_or_assign(head, Annotation<Kind>()); }

    void clear_achievers() noexcept {}

    template<TaskKind Kind, formalism::FactKind F>
    void record_achiever(formalism::PredicateRowKey<F>, const WitnessAnnotation<Kind>&) const noexcept
    {
    }

    template<TaskKind Kind, formalism::FactKind F, bool ThreadSafe>
    std::optional<CostUpdate> publish_annotation(formalism::PredicateRowKey<F> head,
                                                 WitnessAnnotation<Kind> witness,
                                                 PredicateAnnotations<Kind, ThreadSafe>& annotations) const
    { return annotations.insert_if_better(head, Annotation<Kind>(witness)); }

    template<TaskKind Kind, formalism::FactKind F>
    bool try_update_candidate(formalism::PredicateRowKey<F> head, WitnessAnnotation<Kind>&& witness, PredicateAnnotations<Kind, true>& delta_annotations) const
    { return publish_annotation(head, std::move(witness), delta_annotations).has_value(); }

    template<TaskKind Kind, formalism::FactKind F>
    [[nodiscard]] bool can_update(formalism::PredicateRowKey<F> head,
                                  Cost cost,
                                  const PredicateAnnotations<Kind>& annotations,
                                  const PredicateAnnotations<Kind, true>& delta_annotations) const noexcept
    { return cost < std::min(annotations.fetch_cost(head), delta_annotations.fetch_cost(head)); }

    template<TaskKind Kind, formalism::FactKind F>
    CostUpdate commit_annotation(formalism::PredicateRowKey<F> head,
                                 const PredicateAnnotations<Kind, true>& delta_annotations,
                                 PredicateAnnotations<Kind>& annotations) const
    {
        const auto old_cost = annotations.fetch_cost(head);
        if (const auto* delta_annotation = delta_annotations.find(head))
            if (auto update = annotations.insert_if_better(head, *delta_annotation))
                return *update;
        return CostUpdate(old_cost, old_cost);
    }
};

template<TaskKind Kind, AggregationFunctionConcept AggregationFunction>
class MinCostAnnotationWithAchieversPolicy : public MinCostAnnotationPolicy<AggregationFunction>
{
    using PredicateWitness = WitnessAnnotation<Kind>;

public:
    using Achievers = urd::Sequence<PredicateWitness>;

    static constexpr bool records_propositional_achievers = true;

    /// Sized for the predicates of each mutable kind of the program.
    void initialize(formalism::ProgramView<Kind> program)
    {
        m_achievers.for_each_tag([&](auto kind, auto& achievers) { achievers.initialize(program.predicates(kind).size()); });
    }

    void clear_achievers() noexcept;

    template<formalism::FactKind F>
    [[nodiscard]] const Achievers* find_achievers(formalism::PredicateRowKey<F> head) const noexcept;

    template<formalism::FactKind F>
    void record_achiever(formalism::PredicateRowKey<F> head, PredicateWitness witness);

private:
    struct IndexedAchievers
    {
        Achievers achievers;
        urd::Map<RuleKey<Kind>, size_t> indices;
    };

    template<typename F>
    using AchieversByHead = DenseRelationMap<formalism::PredicateTag, F, IndexedAchievers>;

    MutableFamily<AchieversByHead> m_achievers;
};
}

#endif
