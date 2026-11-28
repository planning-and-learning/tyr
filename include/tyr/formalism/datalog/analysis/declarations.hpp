/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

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
