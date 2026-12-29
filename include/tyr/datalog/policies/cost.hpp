// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_POLICIES_COST_HPP_
#define TYR_DATALOG_POLICIES_COST_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/ground/rule_instance.hpp"
#include "tyr/datalog/lifted/rule_instance.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/rule_instance.hpp"
#include "tyr/declarations.hpp"

#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/store.hpp>

namespace tyr::datalog
{

class RuleCostPolicy
{
public:
    template<TaskKind Kind>
    [[nodiscard]] Cost cost(const RuleInstance<Kind>& /*instance*/) const noexcept
    { return static_cast<Cost>(0); }

    void clear() noexcept {}
};

/// A credit per rule instance, zero where none is set.
template<TaskKind Kind>
class RuleCostOverridePolicy
{
public:
    [[nodiscard]] Cost cost(const RuleInstance<Kind>& instance) const
    {
        // A lifted instance grounds its (rule, binding) row on first use: only where a cost may be read by it.
        if (m_costs.empty())
            return static_cast<Cost>(0);
        const auto it = m_costs.find(instance.witness_key());
        return it != m_costs.end() ? it->second : static_cast<Cost>(0);
    }

    void clear() noexcept { m_costs.clear(); }

    void set_cost(RuleKey<Kind> rule_key, Cost cost) { m_costs.insert_or_assign(rule_key, cost); }

private:
    urd::Map<RuleKey<Kind>, Cost> m_costs;
};

}

#endif
