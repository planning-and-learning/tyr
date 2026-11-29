// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_ANALYSIS_DECLARATIONS_HPP_
#define TYR_FORMALISM_DATALOG_ANALYSIS_DECLARATIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/analysis/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

namespace tyr::formalism::analysis
{

using RuleDomainMap = ScopedDomainMap<formalism::Rule<LiftedTag>>;

/// Defined in variable_domains.hpp, so that the sources including this header complete none of their maps.
struct ProgramVariableDomains;

/**
 * Stratification
 */

template<TaskKind Kind>
struct RuleStrata;
}

#endif
