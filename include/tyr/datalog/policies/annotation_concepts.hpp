// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_POLICIES_ANNOTATION_CONCEPTS_HPP_
#define TYR_DATALOG_POLICIES_ANNOTATION_CONCEPTS_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <concepts>
#include <optional>
#include <type_traits>
#include <utility>

namespace tyr::datalog
{

/// A policy that stores the annotations of the predicate facts of kind F.
template<typename T, typename Kind, typename F>
concept AnnotationStoragePolicyFor = requires(T& policy,
                                              const T& const_policy,
                                              formalism::PredicateRowKey<F> head,
                                              WitnessAnnotation<Kind> predicate_witness,
                                              PredicateAnnotations<Kind>& annotations,
                                              PredicateAnnotations<Kind, true>& delta_annotations,
                                              const PredicateAnnotations<Kind, true>& const_delta_annotations) {
    { policy.record_achiever(head, std::move(predicate_witness)) } -> std::same_as<void>;
    { const_policy.publish_annotation(head, std::move(predicate_witness), annotations) } -> std::same_as<std::optional<CostUpdate>>;
    { const_policy.can_update(head, Cost {}, annotations, const_delta_annotations) } -> std::same_as<bool>;
    { const_policy.try_update_candidate(head, std::move(predicate_witness), delta_annotations) } -> std::same_as<bool>;
    { const_policy.commit_annotation(head, const_delta_annotations, annotations) } -> std::same_as<CostUpdate>;
};

template<typename T, typename Kind, typename F>
concept AnnotationInitializingPolicyFor = requires(const T& const_policy, formalism::PredicateRowKey<F> head, PredicateAnnotations<Kind>& annotations) {
    { const_policy.initialize_annotation(head, annotations) } -> std::same_as<void>;
};

/// A policy that gives the initial facts of each mutable fact kind their annotations.
template<typename T, typename Kind>
concept AnnotationInitializingPolicy =
    AnnotationInitializingPolicyFor<T, Kind, formalism::FluentTag> && AnnotationInitializingPolicyFor<T, Kind, formalism::DerivedTag>;

/// A policy that stores the annotations of the predicate facts of each mutable fact kind, their costs aggregated by Aggregation.
template<typename T, typename Kind>
concept AnnotationStoragePolicy = requires { typename T::Aggregation; }
                                  && AnnotationStoragePolicyFor<T, Kind, formalism::FluentTag> && AnnotationStoragePolicyFor<T, Kind, formalism::DerivedTag>;

/// What an annotation policy of any engine has.
template<typename T>
concept AnnotationPolicyBase = requires(T& policy) {
    typename std::bool_constant<T::stores_annotations>;  // known at compile time
    typename std::bool_constant<T::records_propositional_achievers>;
    { policy.clear_achievers() } -> std::same_as<void>;
};

/// An annotation policy of the engine of `Kind`, whose witnesses name rule instances by RuleKey<Kind>.
template<typename T, typename Kind>
concept AnnotationPolicyConcept =
    AnnotationPolicyBase<T> && AnnotationInitializingPolicy<T, Kind> && (!T::stores_annotations || AnnotationStoragePolicy<T, Kind>);

}

#endif
