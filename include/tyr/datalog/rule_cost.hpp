// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_RULE_COST_HPP_
#define TYR_DATALOG_RULE_COST_HPP_

#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/rule_instance.hpp"
#include "tyr/declarations.hpp"

namespace tyr::datalog
{

/// The edge cost of the instance's rule in its binding: its cost's constant, plus the values of its terms.
template<TaskKind Kind>
Cost edge_cost(const RuleInstance<Kind>& instance, const FactSets& fact_sets)
{
    const auto rule_cost = instance.rule().cost();
    auto cost = static_cast<Cost>(rule_cost.constant());
    for (const auto term : rule_cost.terms())
        cost += static_cast<Cost>(lower(evaluate(instance.resolve(term), fact_sets)));
    return cost;
}

}

#endif
