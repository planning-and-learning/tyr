// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/lifted/effect_atom_index.hpp"

#include "tyr/datalog/fact_sets.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/programs/state_inputs.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <optional>
#include <span>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace tyr::planning
{

EffectAtomIndex::EffectAtomIndex(const AppPredicateToActionMapping& predicate_to_action,
                                 const ConditionalEffectToPredicateMapping& effect_to_predicate,
                                 const datalog::TaggedFactSets<formalism::DerivedTag>& facts,
                                 const formalism::Repository& repository) :
    m_effect_to_predicate(&effect_to_predicate),
    m_facts(&facts),
    m_repository(&repository)
{
    for (const auto& [predicate, action] : predicate_to_action)
        m_applicability_predicates.emplace(action.index(), predicate);
}

void EffectAtomIndex::clear() noexcept
{
    for (auto& [_, groups] : m_groups)
        groups.current = false;
}

std::optional<std::pair<EffectAtomIndex::Atoms::const_iterator, EffectAtomIndex::Atoms::const_iterator>>
EffectAtomIndex::atoms(formalism::ActionVariantView<LiftedTag> action,
                       formalism::ConditionalEffectView<LiftedTag> effect,
                       std::span<const urd::index<formalism::Object>> binding)
{
    const auto effect_predicate = m_effect_to_predicate->find(std::pair(action, effect));
    if (effect_predicate == m_effect_to_predicate->end())
        return std::nullopt;

    const auto applicability_predicate = m_applicability_predicates.at(action.index());
    auto& groups = m_groups[effect_predicate->second];
    if (!groups.current)
        rebuild(groups, effect_predicate->second, applicability_predicate, action.arity());

    const auto row = find_row(applicability_predicate, binding);
    if (!row)
        return std::pair(groups.atoms.end(), groups.atoms.end());
    return groups.atoms.equal_range(*row);
}

void EffectAtomIndex::rebuild(Groups& groups,
                              formalism::PredicateView<formalism::DerivedTag> effect_predicate,
                              formalism::PredicateView<formalism::DerivedTag> applicability_predicate,
                              size_t action_arity)
{
    const auto atoms = datalog::rows(*m_facts, effect_predicate);

    // The applicability row of each atom's action binding, which holds since the effect rule's body contains the precondition.
    groups.atoms.clear();
    for (const auto atom : atoms)
    {
        const auto objects = atom.template get<urd::index<formalism::Object>>();
        m_prefix.clear();
        for (size_t i = 0; i < action_arity; ++i)
            m_prefix.push_back(objects[static_cast<std::ptrdiff_t>(i)]);
        const auto row = find_row(applicability_predicate, std::span<const urd::index<formalism::Object>>(m_prefix.data(), m_prefix.size()));
        assert(row && "An effect atom's action binding is applicable.");
        groups.atoms.emplace(*row, atom.index());
    }

    groups.current = true;
}

std::optional<ygg::uint_t> EffectAtomIndex::find_row(formalism::PredicateView<formalism::DerivedTag> applicability_predicate,
                                                     std::span<const urd::index<formalism::Object>> binding)
{
    m_lookup.values.clear();
    for (const auto object : binding)
        m_lookup.values.push_back(object.value);
    m_lookup.relation = applicability_predicate.index();
    const auto atom = m_repository->find(m_lookup);
    if (!atom)
        return std::nullopt;
    return static_cast<ygg::uint_t>(atom->index().get<ygg::Row<formalism::Predicate<formalism::DerivedTag>>>().value);
}

}
