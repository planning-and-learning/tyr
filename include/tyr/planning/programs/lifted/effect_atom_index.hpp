// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_PROGRAMS_LIFTED_EFFECT_ATOM_INDEX_HPP_
#define TYR_PLANNING_PROGRAMS_LIFTED_EFFECT_ATOM_INDEX_HPP_

#include "tyr/datalog/fact_sets.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/programs/state_inputs.hpp"

#include <cstddef>
#include <optional>
#include <ranges>
#include <span>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/dense_multimap.hpp>
#include <urd/repr/maps/index_map.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_data.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{

/// The atoms of the effect predicates of an action or ground task program, grouped by the binding of their action, which an atom's
/// first objects are and the row of the action's applicability atom identifies. An atom's objects are a completed binding of its
/// effect: the action binding followed by objects of the effect's variables for which the effect fires.
class EffectAtomIndex
{
public:
    /// Indexes the atoms of `facts`, interned in `repository`, of the program with the given mappings.
    EffectAtomIndex(const AppPredicateToActionMapping& predicate_to_action,
                    const ConditionalEffectToPredicateMapping& effect_to_predicate,
                    const datalog::TaggedFactSets<formalism::DerivedTag>& facts,
                    const formalism::Repository& repository);

    /// Forgets the grouping after the facts changed; the storage is kept.
    void clear() noexcept;

    /// Calls `apply` with each completed binding of the action's effect in `binding`, which holds the action binding before and after;
    /// an effect without predicate fires once with its action.
    template<typename Apply>
    void for_each_effect_binding(formalism::ActionVariantView<LiftedTag> action,
                                 formalism::ConditionalEffectView<LiftedTag> effect,
                                 urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat>& binding,
                                 Apply apply)
    {
        const auto effect_atoms = atoms(action, effect, binding);
        if (!effect_atoms)
        {
            apply();
            return;
        }
        const auto action_arity = binding.size();
        for (const auto atom : std::ranges::subrange(effect_atoms->first, effect_atoms->second) | std::views::values)
        {
            binding.clear();
            for (const auto object : urd::resolve(atom, *m_repository).template get<urd::index<formalism::Object>>())
                binding.push_back(object);
            apply();
            binding.resize(action_arity);
        }
    }

private:
    using AtomIndex = formalism::PredicateRowKey<formalism::DerivedTag>;

    /// The atoms of one effect predicate, grouped by the applicability row of their action binding, refilled in the
    /// storage held: clear keeps each row's.
    using Atoms = urd::Store<urd::map<ygg::uint_t, AtomIndex>, urd::multi, urd::dense>;

    struct Groups
    {
        bool current = false;
        Atoms atoms;
    };

    /// The atoms of the effect's predicate whose action binding is `binding`, as the entries of its row (an
    /// equal_range), or none if the effect has no predicate.
    std::optional<std::pair<Atoms::const_iterator, Atoms::const_iterator>> atoms(formalism::ActionVariantView<LiftedTag> action,
                                                                                 formalism::ConditionalEffectView<LiftedTag> effect,
                                                                                 std::span<const urd::index<formalism::Object>> binding);

    void rebuild(Groups& groups,
                 formalism::PredicateView<formalism::DerivedTag> effect_predicate,
                 formalism::PredicateView<formalism::DerivedTag> applicability_predicate,
                 size_t action_arity);

    /// The row of the applicability atom of `binding`, if it holds.
    std::optional<ygg::uint_t> find_row(formalism::PredicateView<formalism::DerivedTag> applicability_predicate,
                                        std::span<const urd::index<formalism::Object>> binding);

    const ConditionalEffectToPredicateMapping* m_effect_to_predicate;
    const datalog::TaggedFactSets<formalism::DerivedTag>* m_facts;
    const formalism::Repository* m_repository;
    /// The applicability predicate of each action, by the action's index: the actions are those of one domain.
    urd::Store<urd::map<urd::index<formalism::ActionVariant<LiftedTag>>, formalism::PredicateView<formalism::DerivedTag>>, urd::dense>
        m_applicability_predicates;
    urd::Store<urd::map<formalism::PredicateView<formalism::DerivedTag>, Groups>> m_groups;
    urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat> m_prefix;
    urd::data<ygg::Row<formalism::Predicate<formalism::DerivedTag>>> m_lookup;
};

}

#endif
