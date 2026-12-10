// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/policies/termination.hpp"

#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"

#include <algorithm>
#include <boost/mp11.hpp>
#include <stdexcept>

namespace tyr::datalog
{

static_assert(TerminationPolicyConcept<NoTerminationPolicy>);
static_assert(TerminationPolicyConcept<TerminationPolicy>);

void TerminationPolicy::set_goals(formalism::RuleBodyView<GroundTag> goal, const AddedGoals& added_goals)
{
    boost::mp11::mp_for_each<MutableTags>(
        [&]<typename F>(F)
        {
            for (const auto literal : goal.template literals<F>())
                if (!literal.polarity())
                    throw std::invalid_argument("TerminationPolicy requires positive fluent and derived goals");
        });

    m_goal = goal;
    m_added_goals = added_goals;
}

bool goals_hold(formalism::RuleBodyView<GroundTag> goal, const AddedGoals& added_goals, const FactSets& fact_sets)
{
    return is_applicable(goal, fact_sets)
           && std::ranges::all_of(added_goals, [&](const auto fact) { return contains(fact_sets.template get<formalism::FluentTag>(), fact); });
}

bool TerminationPolicy::should_terminate(const FactSets& fact_sets) const { return m_goal && goals_hold(*m_goal, m_added_goals, fact_sets); }

void TerminationPolicy::clear() noexcept
{
    m_goal = std::nullopt;
    m_added_goals.clear();
}

}
