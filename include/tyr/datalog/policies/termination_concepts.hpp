// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_POLICIES_TERMINATION_CONCEPTS_HPP_
#define TYR_DATALOG_POLICIES_TERMINATION_CONCEPTS_HPP_

#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"

#include <concepts>

namespace tyr::datalog
{

template<typename T>
concept TerminationPolicyConcept = requires(T& p,
                                            const T& cp,
                                            formalism::RuleBodyView<GroundTag> goals,
                                            const FactSets& fact_sets,
                                            const PredicateAnnotations<GroundTag>& annotations,
                                            const PredicateAnnotations<LiftedTag>& lifted_annotations) {
    { p.set_goals(goals) } -> std::same_as<void>;
    { cp.check(fact_sets) } -> std::same_as<bool>;
    { cp.should_terminate(fact_sets) } -> std::same_as<bool>;
    { cp.total_cost(fact_sets, annotations) } -> std::same_as<Cost>;
    { cp.total_cost(fact_sets, lifted_annotations) } -> std::same_as<Cost>;
    { p.reset() } -> std::same_as<void>;
    { p.clear() } -> std::same_as<void>;
};

}

#endif
