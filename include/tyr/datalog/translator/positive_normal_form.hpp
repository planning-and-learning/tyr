// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_TRANSLATOR_POSITIVE_NORMAL_FORM_HPP_
#define TYR_DATALOG_TRANSLATOR_POSITIVE_NORMAL_FORM_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"

#include <functional>
#include <urd/repr/maps/unordered_flat_map.hpp>

namespace tyr::datalog
{

/// The atom that stands for the negation of an atom, by that atom.
template<formalism::FactKind F>
using Complements = urd::Map<urd::index<formalism::Atom<GroundTag, F>>, urd::index<formalism::Atom<GroundTag, F>>>;

using DeleteRules = std::function<urd::Sequence<formalism::RuleView<GroundTag>>(const Complements<formalism::FluentTag>&)>;

struct PositiveNormalForm
{
    using RuleMapping = urd::Map<urd::index<formalism::Rule<GroundTag>>, urd::index<formalism::Rule<GroundTag>>>;

    formalism::ProgramView<GroundTag> program;
    RuleMapping rules;    ///< The rule in place of each of the program's.
    RuleMapping deletes;  ///< The rule in place of each delete rule that makes a complement hold.
    /// A fluent atom's complement holds in a state where the atom does not: the evaluation inserts it.
    Complements<formalism::FluentTag> fluent_complements;
    Complements<formalism::DerivedTag> derived_complements;
};

/// Writes the program into `repository`, a layer over the program's, with a complement atom in place of each negated
/// fluent or derived atom, so that a delete relaxation keeps negated conditions. `delete_rules_of` gives, for the
/// fluent complements, the rules, of `repository`, whose heads are the atoms with one that they make false: they derive the
/// complements of these. It is called again where their conditions need further complements. No rule makes a derived atom false: its
/// complement holds where each of its rules has a condition that fails. A condition on an atom of the same recursion
/// counts as failing, and so does a numeric constraint: a complement may hold where the atom does too, but never the
/// other way around. The rules keep no numeric constraints: they are taken to hold.
[[nodiscard]] PositiveNormalForm
to_positive_normal_form(formalism::ProgramView<GroundTag> program, const DeleteRules& delete_rules_of, formalism::Repository& repository);
}

#endif
