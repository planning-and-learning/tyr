// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_TRANSLATOR_RULE_MAPPING_HPP_
#define TYR_DATALOG_TRANSLATOR_RULE_MAPPING_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>

namespace tyr::datalog
{

/// The rule of a program transformation's output that replaces each rule of its source program, rewritten or copied; source
/// rules index the source program's repository.
using RuleMapping = urd::Store<urd::map<urd::index<formalism::Rule<LiftedTag>>, urd::index<formalism::Rule<LiftedTag>>>>;

/// The output of a program transformation.
struct RewrittenProgram
{
    formalism::ProgramView<LiftedTag> program;
    RuleMapping rules;
};

}

#endif
