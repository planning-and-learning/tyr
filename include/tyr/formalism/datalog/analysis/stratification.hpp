// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_ANALYSIS_STRATIFICATION_HPP_
#define TYR_FORMALISM_DATALOG_ANALYSIS_STRATIFICATION_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
// for Program (ptr only), Rule

#include <urd/elements/flat_containers.hpp>
#include <yggdrasil/formatting/cista_formatters.hpp>

namespace tyr::formalism::analysis
{

/// The rules of a stratum: those whose heads it holds.
template<TaskKind Kind>
using RuleStratum = urd::Store<urd::sequence<urd::index<formalism::Rule<Kind>>>, urd::flat>;

/// A program's rules by stratum, lowest first: a rule's negative literals read relations of lower strata only.
template<TaskKind Kind>
struct RuleStrata
{
    urd::Store<urd::sequence<RuleStratum<Kind>>> data;
};

/// The least strata of the program's rules, over its relations (predicates and fluent functions); throws if a relation
/// depends negatively on itself.
template<TaskKind Kind>
RuleStrata<Kind> compute_rule_stratification(formalism::ProgramView<Kind> program);
}

#endif
