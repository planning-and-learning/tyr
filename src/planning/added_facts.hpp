// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ADDED_FACTS_HPP_
#define TYR_SRC_PLANNING_ADDED_FACTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/queries.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <ranges>
#include <urd/elements/index.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// What effects (and timed initial literals) may make true, as decided without a state: per atom in a ground task, per
/// predicate in a lifted one (any atom of a predicate something adds may be added).
template<TaskKind Kind>
class AddedFacts;

template<>
class AddedFacts<GroundTag>
{
public:
    void insert(formalism::ConditionalEffectView<GroundTag> effect)
    {
        for (const auto fact : effect.effect().template facts<formalism::PositiveTag>())
            if (const auto atom = fact.atom())
                m_atoms.insert(atom->index());
    }

    void insert(formalism::TimedLiteralView timed_literal)
    {
        for (const auto fact : timed_literal.add_facts())
            m_atoms.insert(fact.atom().value().index());
    }

    /// Whether `fact` may be added: a fact naming no atom (a variable's none value) is not ruled out.
    [[nodiscard]] bool may_be_added(formalism::FDRFactView<formalism::FluentTag> fact) const
    {
        const auto atom = fact.atom();
        return !atom || m_atoms.contains(atom->index());
    }

private:
    urd::Store<urd::set<urd::index<formalism::Atom<GroundTag, formalism::FluentTag>>>> m_atoms;
};

template<>
class AddedFacts<LiftedTag>
{
public:
    void insert(formalism::ConditionalEffectView<LiftedTag> effect)
    {
        for (const auto literal : effect.effect().literals())
            if (literal.polarity())
                m_predicates.insert(literal.atom().predicate().index());
    }

    void insert(formalism::TimedLiteralView timed_literal)
    {
        for (const auto fact : timed_literal.add_facts())
            m_predicates.insert(fact.atom().value().predicate().index());
    }

    [[nodiscard]] bool may_be_added(formalism::LiteralView<LiftedTag, formalism::FluentTag> literal) const
    { return m_predicates.contains(literal.atom().predicate().index()); }

private:
    urd::Store<urd::set<urd::index<formalism::Predicate<formalism::FluentTag>>>> m_predicates;
};

/// What the effects of `task`'s actions and its timed initial literals may make true.
template<TaskKind Kind>
AddedFacts<Kind> added_facts_of(formalism::TaskView<Kind> task)
{
    auto added = AddedFacts<Kind> {};
    for (const auto action : actions_of(task))
        formalism::for_each_effect(action, [&](formalism::ConditionalEffectView<Kind> effect, formalism::OutcomePath /*path*/) { added.insert(effect); });
    for (const auto timed_literal : task.timed_literals())
        added.insert(timed_literal);
    return added;
}

}  // namespace tyr::planning

#endif
