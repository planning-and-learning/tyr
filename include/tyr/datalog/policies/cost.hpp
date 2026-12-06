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
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <gtl/phmap.hpp>
#include <type_traits>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/formalism/declarations.hpp>

namespace tyr::datalog
{

class RuleCostPolicy
{
public:
    RuleCostPolicy() = default;

    template<TaskKind Kind>
    [[nodiscard]] Cost cost(const RuleInstance<Kind>& /*instance*/) const noexcept
    { return static_cast<Cost>(0); }

    void clear() noexcept {}

    template<typename RuleKey>
    void set_cost(RuleKey, Cost) noexcept
    {
    }
};

template<TaskKind Kind>
class RuleCostOverrideStorage
{
    using CostMap = urd::Store<urd::map<RuleKey<Kind>, Cost>>;

public:
    RuleCostOverrideStorage() = default;

    explicit RuleCostOverrideStorage(CostMap costs) : m_costs(std::move(costs)) {}

    [[nodiscard]] Cost cost(RuleKey<Kind> rule_key) const
    {
        if (const auto it = m_costs.find(rule_key); it != m_costs.end())
            return it->second;
        return static_cast<Cost>(0);
    }

    void clear() noexcept { m_costs.clear(); }

    void set_cost(RuleKey<Kind> rule_key, Cost cost) { m_costs.insert_or_assign(rule_key, cost); }

    [[nodiscard]] const CostMap& costs() const noexcept { return m_costs; }

    CostMap& costs() noexcept { return m_costs; }

private:
    CostMap m_costs;
};

template<TaskKind Kind>
class RuleCostOverridePolicy
{
public:
    /// The rule an action is translated to: actions are mapped by rule, a lifted rule's by its rule alone.
    using Rule = urd::index<formalism::Rule<Kind>>;
    using Action = std::conditional_t<std::same_as<Kind, GroundTag>, formalism::ActionVariantView<GroundTag>, formalism::ActionVariantView<LiftedTag>>;

private:
    using RuleToActionMapping = urd::Store<urd::map<Rule, urd::Store<urd::sequence<Action>>>>;

public:
    RuleCostOverridePolicy() = default;

    /// With action costs: each rule's actions (`predicate_rule_to_action`), and the repository that holds the action
    /// bindings whose costs are set (the task's, its layers included). Default-constructed, it has none: a rule's credit
    /// is its override alone.
    RuleCostOverridePolicy(const RuleToActionMapping& predicate_rule_to_action, const formalism::Repository& action_repository) noexcept :
        m_predicate_rule_to_action(&predicate_rule_to_action),
        m_action_repository(&action_repository)
    {
    }

    /// The credit of a rule instance: its override, else the largest cost of its actions. Read only: the policy is shared
    /// by the workers evaluating rules in parallel; a lookup writes into the instance's (the worker's) builder.
    [[nodiscard]] Cost cost(const RuleInstance<Kind>& instance) const
    {
        // A lifted instance grounds its (rule, binding) row on first use: only where a cost may be read by it.
        if (const auto& costs = storage().costs(); !costs.empty())
            if (const auto it = costs.find(instance.witness_key()); it != costs.end())
                return it->second;
        return action_cost(instance);
    }

    void clear() noexcept
    {
        predicate_storage.clear();
        m_action_costs.clear();
    }

    /// The cost of an action's binding: a row the action repository the policy was made with holds.
    void set_action_cost(formalism::ActionRowView action, Cost cost) { m_action_costs.insert_or_assign(action, cost); }

    void set_cost(RuleKey<Kind> rule_key, Cost cost) { storage().set_cost(rule_key, cost); }

private:
    auto& storage() noexcept { return predicate_storage; }

    [[nodiscard]] const auto& storage() const noexcept { return predicate_storage; }

    [[nodiscard]] const auto* mapping() const noexcept { return m_predicate_rule_to_action; }

    /// The credit of a rule is the largest credit of its actions: the rule is the cheapest of their parallel arcs.
    [[nodiscard]] Cost action_cost(const RuleInstance<GroundTag>& instance) const
        requires std::same_as<Kind, GroundTag>
    {
        const auto* rule_to_action = mapping();
        if (!rule_to_action)
            return static_cast<Cost>(0);

        const auto actions = rule_to_action->find(instance.witness_key());
        if (actions == rule_to_action->end())
            return static_cast<Cost>(0);
        auto credit = static_cast<Cost>(0);
        for (const auto action : actions->second)
            if (const auto cost = m_action_costs.find(urd::resolve(formalism::row_of(action).index(), *m_action_repository)); cost != m_action_costs.end())
                credit = std::max(credit, cost->second);
        return credit;
    }

    [[nodiscard]] Cost action_cost(const RuleInstance<LiftedTag>& instance) const
        requires std::same_as<Kind, LiftedTag>
    {
        const auto* rule_to_action = mapping();
        if (!rule_to_action)
            return static_cast<Cost>(0);

        const auto actions = rule_to_action->find(instance.rule().index());
        if (actions == rule_to_action->end())
            return static_cast<Cost>(0);
        if (m_action_costs.empty())
            return static_cast<Cost>(0);
        // The row is grounded only here, where its values are read.
        const auto rule_binding = instance.cost_key();
        // An action's binding is the first values of the rule's row, its arity many: written into a scratch row of the
        // worker's builder and found in the task's repository (only a row it holds may have its cost set).
        const auto values = rule_binding.values();
        auto lookup = instance.builder().scratch<ygg::Row<formalism::ActionVariant<LiftedTag>>>();
        auto credit = static_cast<Cost>(0);
        for (const auto action : actions->second)
        {
            const auto arity = action.arity();
            if (values.size() < arity)
                continue;
            lookup->relation = action.index();
            lookup->values.assign(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(arity));
            const auto binding = m_action_repository->find(*lookup);
            if (!binding.has_value())
                continue;
            if (const auto cost = m_action_costs.find(*binding); cost != m_action_costs.end())
                credit = std::max(credit, cost->second);
        }
        return credit;
    }

    RuleCostOverrideStorage<Kind> predicate_storage;
    const RuleToActionMapping* m_predicate_rule_to_action { nullptr };
    /// The repository that holds the action bindings (with the mapping: none without action costs), and their costs.
    const formalism::Repository* m_action_repository { nullptr };
    gtl::flat_hash_map<formalism::ActionRowView, Cost, urd::Hash<formalism::ActionRowView>, urd::EqualTo<formalism::ActionRowView>> m_action_costs;
};

}

#endif
