// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_FORMALISM_PLANNING_ANALYSIS_CONSTRAINT_DOMAINS_HPP_
#define TYR_SRC_FORMALISM_PLANNING_ANALYSIS_CONSTRAINT_DOMAINS_HPP_

#include "../../analysis/domain_sets.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/analysis/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"

#include <cstdint>
#include <utility>
#include <vector>
#include <urd/elements/index.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::analysis
{
/// The static atoms of a task: each a static predicate with its objects.
using StaticAtomSet = urd::Store<urd::set<std::pair<urd::index<formalism::Predicate<formalism::StaticTag>>, std::vector<urd::index<formalism::Object>>>>>;

/// What the domains of a formula's quantifiers are read from: what each predicate can ever hold (an over-approximation of
/// its atoms over the task's), the static atoms, and the objects a variable ranges over unrestricted.
struct ConstraintFacts
{
    const TmpPredicateDomainMap<formalism::StaticTag>& static_predicate_domains;
    const TmpPredicateDomainMap<formalism::FluentTag>& fluent_predicate_domains;
    const TmpPredicateDomainMap<formalism::DerivedTag>& derived_predicate_domains;
    const StaticAtomSet& static_atoms;
    const urd::Store<urd::set<urd::index<formalism::Object>>>& universe;
};

/// Adds to `out` the domain of each variable a quantifier of `constraint` binds (a formula over the state trajectory whose
/// free variables are its `width` first positions: an action's parameters for its preferences, none otherwise): the
/// objects for which its instance may differ from the quantifier's identity (true under forall, false under exists).
///
/// An instance is the identity where one of its guards decides it: a literal of a state formula's condition that alone,
/// never holding, makes the operand false (exists), or a condition of static literals only that alone, holding, makes it
/// true (forall), in every trajectory. A positive literal never holds outside its predicate's domain (`facts`); a negated
/// static one where its atom is static; a static condition holds where its literals do in the static atoms (read for a
/// single variable). Each operator passes on the guards that decide it (an operator over a window that may be empty or
/// missed passes on none for the value it would then take); a variable bound twice (variables not uniquified) gets the
/// union of its binders' domains, sound for each.
void insert_constraint_domains(formalism::ConstraintView<LiftedTag> constraint, std::uint32_t width, const ConstraintFacts& facts, ConstraintDomainMap& out);
}

#endif
