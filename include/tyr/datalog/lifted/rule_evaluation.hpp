// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_RULE_EVALUATION_HPP_
#define TYR_DATALOG_LIFTED_RULE_EVALUATION_HPP_

#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/cost_buckets.hpp"
#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/lifted/rule_instance.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/rule_cost.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <algorithm>
#include <boost/mp11.hpp>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/repr/values/indexed.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace tyr::datalog
{

/// What a rule instance is evaluated against: the facts, for its numeric constraints, and the costs of the atoms.
class RuleEvaluationInput
{
public:
    RuleEvaluationInput(FactSets fact_sets, const PredicateAnnotations<LiftedTag>& predicate_annotations) noexcept :
        m_fact_sets(fact_sets),
        m_predicate_annotations(&predicate_annotations)
    {
    }

    [[nodiscard]] const FactSets& fact_sets() const noexcept { return m_fact_sets; }

    [[nodiscard]] const PredicateAnnotations<LiftedTag>& predicate_annotations() const noexcept { return *m_predicate_annotations; }

private:
    FactSets m_fact_sets;
    const PredicateAnnotations<LiftedTag>* m_predicate_annotations = nullptr;
};

struct PredicateCandidate
{
    Cost cost;
    Cost queue_label;
};

/// The heads of kind F that rule instances updated in one iteration, each once, and their achievers.
template<formalism::FactKind F>
class PredicateHeadUpdates
{
private:
    using Binding = formalism::PredicateRowKey<F>;
    using Witness = WitnessAnnotation<LiftedTag>;

    /// The rows seen per relation; only membership is queried, so the order of bindings stays that of their first insertion.
    urd::Sequence<urd::Set<urd::index<ygg::Row<formalism::Predicate<F>>>, urd::dense, urd::proportional_clear>> m_seen_rows;
    urd::Sequence<Binding> m_bindings;
    urd::Sequence<PredicateAchiever<LiftedTag, F>> m_achievers;

public:
    [[nodiscard]] const urd::Sequence<Binding>& bindings() const noexcept { return m_bindings; }

    /// Mutable: reducing the updates moves the achievers out.
    urd::Sequence<PredicateAchiever<LiftedTag, F>>& achievers() noexcept { return m_achievers; }

    void clear() noexcept
    {
        for (const auto binding : m_bindings)
            m_seen_rows[binding.template get<formalism::Predicate<F>>().value].clear();
        m_bindings.clear();
        m_achievers.clear();
    }

    void insert(Binding binding)
    {
        const auto relation = static_cast<size_t>(binding.template get<formalism::Predicate<F>>().value);
        if (relation >= m_seen_rows.size())
            m_seen_rows.resize(relation + 1);
        if (m_seen_rows[relation].insert(binding.template get<ygg::Row<formalism::Predicate<F>>>()).second)
            m_bindings.push_back(binding);
    }

    void insert_achiever(Binding head, Witness witness) { m_achievers.push_back(PredicateAchiever<LiftedTag, F> { head, witness }); }
};

/// The head updates of each mutable fact kind.
using PredicateHeadUpdateFamily = MutableFamily<PredicateHeadUpdates>;

template<AnnotationPolicyConcept<LiftedTag> AP>
void reduce_predicate_head_updates(PredicateHeadUpdateFamily& head_update_family,
                                   [[maybe_unused]] AP& annotation_policy,
                                   const FactSets& facts,
                                   [[maybe_unused]] PredicateAnnotations<LiftedTag, true>& delta_annotations,
                                   [[maybe_unused]] PredicateAnnotations<LiftedTag>& annotations,
                                   CostBuckets& cost_buckets,
                                   [[maybe_unused]] PendingPredicateAchieverFamily<LiftedTag>& pending_achievers)
{
    head_update_family.for_each_tag(
        [&](auto kind, auto& head_updates)
        {
            const auto& fact_sets = facts.get(kind);
            if constexpr (AP::records_propositional_achievers)
                for (auto& achiever : head_updates.achievers())
                    insert_pending_achiever(pending_achievers, achiever);

            for (const auto head : head_updates.bindings())
            {
                if constexpr (AP::stores_annotations)
                {
                    const auto* delta_annotation = delta_annotations.find(head);
                    if (contains(fact_sets, head))
                    {
                        assert((!delta_annotation || delta_annotation->cost() >= annotations.fetch_cost(head)) && "A committed predicate label must be final.");
                        continue;
                    }

                    if (!delta_annotation && !annotations.find(head))
                        continue;
                    cost_buckets.update(annotation_policy.commit_annotation(head, delta_annotations, annotations), head);
                }
                else if (!contains(fact_sets, head))
                {
                    cost_buckets.insert(static_cast<Cost>(0), head);
                }
            }
        });
}

template<AnnotationPolicyConcept<LiftedTag> AP, RuleCostPolicyConcept<LiftedTag> CP>
struct RuleUpdateInput
{
    RuleInstance<LiftedTag> rule_instance;
    RuleEvaluationInput evaluation;
    AP* annotation_policy = nullptr;
    const CP* cost_policy = nullptr;
};

template<AnnotationPolicyConcept<LiftedTag> AP, RuleCostPolicyConcept<LiftedTag> CP>
RuleUpdateInput<AP, CP> make_rule_update_input(RuleInstance<LiftedTag> rule_instance,
                                               FactSets fact_sets,
                                               const PredicateAnnotations<LiftedTag>& predicate_annotations,
                                               AP& annotation_policy,
                                               const CP& cost_policy)
{ return { std::move(rule_instance), RuleEvaluationInput { fact_sets, predicate_annotations }, &annotation_policy, &cost_policy }; }

enum class RuleUpdateStatus : std::uint8_t
{
    Unavailable,
    Pruned,
    Completed,
};

struct RuleUpdateResult
{
    RuleUpdateStatus status = RuleUpdateStatus::Unavailable;
    std::optional<Cost> queue_label;

    [[nodiscard]] bool is_handled() const noexcept { return status == RuleUpdateStatus::Pruned || status == RuleUpdateStatus::Completed; }
};

namespace rule_evaluation_detail
{

struct AlwaysContinue
{
    constexpr bool operator()(Cost, Cost) const noexcept { return true; }
};

struct EvaluationState
{
    Cost support_cost;
    Cost raw_edge;
};

template<typename CP>
Cost rule_credit(const CP& policy, RuleInstance<LiftedTag>& instance)
{
    if constexpr (std::same_as<std::remove_cvref_t<CP>, RuleCostPolicy>)
        return static_cast<Cost>(0);
    else
        return policy.cost(instance);
}

/// The cost of the instance's body atoms, where they all have one and its numeric constraints hold on the facts.
template<typename AP, typename CanContinue>
std::optional<EvaluationState> evaluate_annotated_rule(RuleInstance<LiftedTag>& instance, const AP&, const RuleEvaluationInput& input, CanContinue can_continue)
{
    using Aggregation = typename AP::Aggregation;
    const auto aggregate = Aggregation {};
    auto state = EvaluationState { Aggregation::identity(), edge_cost(instance, input.fact_sets()) };

    if (!can_continue(state.support_cost, state.raw_edge))
        return std::nullopt;

    auto supported = true;
    boost::mp11::mp_for_each<MutableTags>(
        [&]<typename F>(F)
        {
            for (const auto literal : instance.body().literals(F {}))
            {
                if (!supported)
                    return;
                if (!literal.polarity())
                    continue;

                const auto binding = instance.resolve(literal.atom()).index();
                const auto* annotation = input.predicate_annotations().find(binding);
                if (!annotation || annotation->cost() == std::numeric_limits<Cost>::max())
                {
                    supported = false;
                    return;
                }

                state.support_cost = aggregate(state.support_cost, annotation->cost());
                supported = can_continue(state.support_cost, state.raw_edge);
            }
        });
    if (!supported)
        return std::nullopt;

    for (const auto constraint : instance.body().numeric_constraints())
        if (!evaluate(instance.resolve(constraint), input.fact_sets()))
            return std::nullopt;

    return state;
}

}

template<typename AP, typename CP, typename CanContinue = rule_evaluation_detail::AlwaysContinue>
std::optional<PredicateCandidate> evaluate_predicate_candidate(RuleInstance<LiftedTag>& instance,
                                                               const AP& annotation_policy,
                                                               const CP& cost_policy,
                                                               const RuleEvaluationInput& input,
                                                               CanContinue can_continue = {})
{
    if constexpr (!AP::stores_annotations)
    {
        return PredicateCandidate { static_cast<Cost>(0), static_cast<Cost>(0) };
    }
    else
    {
        const auto state = rule_evaluation_detail::evaluate_annotated_rule(instance, annotation_policy, input, can_continue);
        if (!state)
            return std::nullopt;

        const auto cost = state->support_cost + reduce_cost(state->raw_edge, rule_evaluation_detail::rule_credit(cost_policy, instance));
        return PredicateCandidate { cost, cost };
    }
}

template<typename AP, typename CP>
auto evaluate_propositional_candidate(RuleInstance<LiftedTag>& rule_instance,
                                      const AP& annotation_policy,
                                      const CP& cost_policy,
                                      const RuleEvaluationInput& input,
                                      Cost best_cost,
                                      Cost min_support)
{
    auto pruned = false;
    if constexpr (AP::stores_annotations && !AP::records_propositional_achievers && std::same_as<CP, RuleCostPolicy>)
    {
        auto candidate = evaluate_predicate_candidate(rule_instance,
                                                      annotation_policy,
                                                      cost_policy,
                                                      input,
                                                      [&](const Cost support_cost, const Cost edge)
                                                      {
                                                          pruned = std::max(support_cost, min_support) + edge >= best_cost;
                                                          return !pruned;
                                                      });
        assert((!candidate || candidate->cost >= min_support) && "The support of a rule instance is below its bound.");
        return std::pair(std::move(candidate), pruned);
    }
    else
    {
        return std::pair(evaluate_predicate_candidate(rule_instance, annotation_policy, cost_policy, input), false);
    }
}

/// The heads of kind F of a rule's binding.
template<typename F>
using HeadBindings = urd::Sequence<formalism::PredicateRowKey<F>>;

/// Whether the rule instance has no head of any kind.
inline bool has_no_heads(const MutableFamily<HeadBindings>& heads)
{
    auto result = true;
    boost::mp11::mp_for_each<MutableTags>([&]<typename F>(F) { result = result && heads.get(F {}).empty(); });
    return result;
}

/// The cost below which a candidate improves some head of the instance: each head's best cost, committed or staged,
/// the most of them over the heads of every kind. A candidate at or above it improves none.
inline Cost
best_head_cost(const MutableFamily<HeadBindings>& heads, const RuleEvaluationInput& input, const PredicateAnnotations<LiftedTag, true>& delta_annotations)
{
    auto best_cost = static_cast<Cost>(0);
    boost::mp11::mp_for_each<MutableTags>(
        [&]<typename F>(F)
        {
            for (const auto head : heads.get(F {}))
                best_cost = std::max(best_cost, std::min(input.predicate_annotations().fetch_cost(head), delta_annotations.fetch_cost(head)));
        });
    return best_cost;
}

/// Prunes only once the instance cannot improve any of its heads.
template<typename AP, typename CP>
auto evaluate_propositional_candidate(const MutableFamily<HeadBindings>& heads,
                                      RuleInstance<LiftedTag>& rule_instance,
                                      const AP& annotation_policy,
                                      const CP& cost_policy,
                                      const RuleEvaluationInput& input,
                                      const PredicateAnnotations<LiftedTag, true>& delta_annotations,
                                      Cost min_support)
{ return evaluate_propositional_candidate(rule_instance, annotation_policy, cost_policy, input, best_head_cost(heads, input, delta_annotations), min_support); }

inline WitnessAnnotation<LiftedTag> materialize_witness(RuleInstance<LiftedTag>& instance, const PredicateCandidate& candidate)
{ return WitnessAnnotation<LiftedTag>(instance.witness_key(), candidate.cost); }

/// Updates the heads of kind F of the rule instance with its candidate, the cost every head of the instance shares, and
/// records each one as updated.
template<formalism::FactKind F, AnnotationPolicyConcept<LiftedTag> AP, RuleCostPolicyConcept<LiftedTag> CP>
void apply_propositional_candidate_to(const HeadBindings<F>& heads,
                                      RuleUpdateInput<AP, CP>& input,
                                      PredicateHeadUpdates<F>& head_updates,
                                      PredicateAnnotations<LiftedTag, true>& delta_annotations,
                                      const PredicateCandidate& candidate)
{
    if constexpr (AP::stores_annotations)
    {
        for (const auto head : heads)
        {
            const auto can_update = input.annotation_policy->can_update(head, candidate.cost, input.evaluation.predicate_annotations(), delta_annotations);
            if constexpr (AP::records_propositional_achievers)
            {
                auto witness = materialize_witness(input.rule_instance, candidate);
                if (can_update)
                {
                    head_updates.insert_achiever(head, witness);
                    input.annotation_policy->try_update_candidate(head, std::move(witness), delta_annotations);
                }
                else
                {
                    head_updates.insert_achiever(head, std::move(witness));
                }
            }
            else if (can_update)
            {
                input.annotation_policy->try_update_candidate(head, materialize_witness(input.rule_instance, candidate), delta_annotations);
            }
        }
    }
    // A previously staged certificate may still need to become an available fact after a resumed solve.
    for (const auto head : heads)
        head_updates.insert(head);
}

/// Updates each head of the rule instance, of every kind, with its candidate (none where it is pruned or not available),
/// sharing one witness.
template<AnnotationPolicyConcept<LiftedTag> AP, RuleCostPolicyConcept<LiftedTag> CP>
RuleUpdateResult apply_propositional_candidate(const MutableFamily<HeadBindings>& heads,
                                               RuleUpdateInput<AP, CP>& input,
                                               PredicateHeadUpdateFamily& head_updates,
                                               PredicateAnnotations<LiftedTag, true>& delta_annotations,
                                               const std::optional<PredicateCandidate>& candidate,
                                               bool pruned)
{
    if (!candidate)
    {
        if (!pruned)
            return { RuleUpdateStatus::Unavailable, std::nullopt };

        // A staged annotation can still need its head restored to the cost frontier after resume.
        head_updates.for_each_tag(
            [&](auto kind, auto& updates)
            {
                for (const auto head : heads.get(kind))
                    updates.insert(head);
            });
        return { RuleUpdateStatus::Pruned, std::nullopt };
    }

    head_updates.for_each_tag([&](auto kind, auto& updates)
                              { apply_propositional_candidate_to(heads.get(kind), input, updates, delta_annotations, *candidate); });
    return { RuleUpdateStatus::Completed, candidate->queue_label };
}

/// Evaluates the rule instance once and updates each of its heads with the shared witness. `min_support` bounds the cost of
/// its body from below: where that improves no head, the body is not read.
template<AnnotationPolicyConcept<LiftedTag> AP, RuleCostPolicyConcept<LiftedTag> CP>
RuleUpdateResult insert_propositional_update(const MutableFamily<HeadBindings>& heads,
                                             RuleUpdateInput<AP, CP>& input,
                                             PredicateHeadUpdateFamily& head_updates,
                                             PredicateAnnotations<LiftedTag, true>& delta_annotations,
                                             Cost min_support = static_cast<Cost>(0))
{
    assert(!has_no_heads(heads));
    const auto [candidate, pruned] = evaluate_propositional_candidate(heads,
                                                                      input.rule_instance,
                                                                      *input.annotation_policy,
                                                                      *input.cost_policy,
                                                                      input.evaluation,
                                                                      delta_annotations,
                                                                      min_support);
    return apply_propositional_candidate(heads, input, head_updates, delta_annotations, candidate, pruned);
}

}

#endif
