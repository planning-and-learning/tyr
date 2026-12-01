// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_FORMALISM_PLANNING_ANALYSIS_CONSTRAINT_DOMAINS_HPP_
#define TYR_SRC_FORMALISM_PLANNING_ANALYSIS_CONSTRAINT_DOMAINS_HPP_

#include "../../analysis/domain_sets.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/analysis/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"

#include <cstdint>
#include <urd/elements/index.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::analysis
{
/// Adds to `out` the domain of each variable a quantifier of `constraint` binds (a formula over the state trajectory whose
/// free variables are its `width` first positions: an action's parameters for its preferences, none otherwise): the
/// objects for which its instance may differ from the quantifier's identity (true under forall, false under exists).
///
/// An instance is the identity where one of its guards is never true: a state formula's derived atom that alone, never
/// holding, makes the operand false (exists) or true (forall) in every trajectory; never holding means its objects lie
/// outside its predicate's domain (`derived_predicate_domains`, an over-approximation of what can hold). So a variable
/// ranges over `universe` intersected, for each guard that reads it, with the guard's predicate domain at its position.
/// Each operator passes on the guards that decide it (an operator over a window that may be empty or missed passes on
/// none for the value it would then take); a variable bound twice (variables not uniquified) gets the union of its
/// binders' domains, sound for each.
void insert_constraint_domains(formalism::ConstraintView<LiftedTag> constraint,
                               std::uint32_t width,
                               const TmpPredicateDomainMap<formalism::DerivedTag>& derived_predicate_domains,
                               const urd::Store<urd::set<urd::index<formalism::Object>>>& universe,
                               ConstraintDomainMap& out);
}

#endif
