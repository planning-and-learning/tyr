// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HEURISTICS_ACTION_COST_POLICY_HPP_
#define TYR_PLANNING_HEURISTICS_ACTION_COST_POLICY_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/ground/rule_instance.hpp"
#include "tyr/datalog/lifted/rule_instance.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/rule_instance.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/programs/rpg.hpp"

#include <algorithm>
#include <cstddef>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace tyr::planning
{

/// The credit of a rule instance is the largest cost of its actions: the rule is the cheapest of their parallel arcs.
template<TaskKind Kind>
class ActionCostPolicy
{
public:
    /// `action_repository` holds the bindings whose costs are set: the task's. A lifted rule's are looked up in it.
    ActionCostPolicy(const RuleToActionBindingMapping<Kind>& rule_to_action, const formalism::Repository& action_repository) noexcept :
        m_rule_to_action(&rule_to_action),
        m_action_repository(&action_repository)
    {
    }

    /// Read only: the policy is shared by the workers evaluating rules in parallel; a lookup writes into the instance's
    /// (the worker's) builder.
    [[nodiscard]] datalog::Cost cost(const datalog::RuleInstance<Kind>& instance) const
    {
        auto credit = static_cast<datalog::Cost>(0);
        if (m_costs.empty())
            return credit;
        const auto actions = m_rule_to_action->find(instance.rule().index());
        if (actions == m_rule_to_action->end())
            return credit;
        for_each_action_binding(instance,
                                actions->second,
                                [&](const auto action_binding)
                                {
                                    if (const auto it = m_costs.find(action_binding); it != m_costs.end())
                                        credit = std::max(credit, it->second);
                                });
        return credit;
    }

    void clear() noexcept { m_costs.clear(); }

    void set_cost(formalism::ActionRowView action_binding, datalog::Cost cost) { m_costs.insert_or_assign(action_binding, cost); }

private:
    template<typename Callback>
    void for_each_action_binding(const datalog::RuleInstance<GroundTag>& /*instance*/,
                                 const urd::Sequence<formalism::ActionRowView>& actions,
                                 Callback callback) const
    {
        for (const auto action_binding : actions)
            callback(action_binding);
    }

    /// Calls back the bindings the repository holds: only theirs may have a cost.
    template<typename Callback>
    void for_each_action_binding(const datalog::RuleInstance<LiftedTag>& instance,
                                 const urd::Sequence<formalism::ActionVariantView<LiftedTag>>& actions,
                                 Callback callback) const
    {
        // An action's binding is the first values of the rule's row, its arity many.
        const auto values = instance.cost_key().values();
        auto lookup = instance.builder().scratch<ygg::Row<formalism::ActionVariant<LiftedTag>>>();
        for (const auto action : actions)
        {
            const auto arity = action.arity();
            if (values.size() < arity)
                continue;
            lookup->relation = action.index();
            lookup->values.assign(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(arity));
            if (const auto action_binding = m_action_repository->find(*lookup))
                callback(*action_binding);
        }
    }

    const RuleToActionBindingMapping<Kind>* m_rule_to_action;
    const formalism::Repository* m_action_repository;
    urd::Map<formalism::ActionRowView, datalog::Cost> m_costs;
};

}

#endif
