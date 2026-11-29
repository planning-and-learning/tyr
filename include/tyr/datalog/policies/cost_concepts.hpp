// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_POLICIES_COST_CONCEPTS_HPP_
#define TYR_DATALOG_POLICIES_COST_CONCEPTS_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/rule_instance.hpp"
#include "tyr/declarations.hpp"

#include <concepts>

namespace tyr::datalog
{

/// A rule instance's credit is read from the instance (a ground rule, or a lifted rule's binding with the worker's
/// builder): read only, the policy is shared by the workers; its overrides are set by rule key.
template<typename T, typename Kind>
concept RuleCostPolicyFor = requires(T& policy, const T& const_policy, const RuleInstance<Kind>& instance, RuleKey<Kind> rule_key, Cost cost) {
    { const_policy.cost(instance) } -> std::same_as<Cost>;
    { policy.clear() } -> std::same_as<void>;
    { policy.set_cost(rule_key, cost) } -> std::same_as<void>;
};

template<typename T>
concept RuleCostPolicyConcept = RuleCostPolicyFor<T, GroundTag> || RuleCostPolicyFor<T, LiftedTag>;

}

#endif
