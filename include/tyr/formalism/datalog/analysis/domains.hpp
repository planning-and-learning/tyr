// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_ANALYSIS_DOMAINS_HPP_
#define TYR_FORMALISM_DATALOG_ANALYSIS_DOMAINS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/analysis/program_analysis.hpp"
#include "tyr/formalism/datalog/analysis/variable_domains.hpp"
#include "tyr/formalism/datalog/declarations.hpp"

#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>

namespace tyr::formalism::analysis
{
ProgramVariableDomains compute_variable_domains(formalism::ProgramView<LiftedTag> program);

ProgramAnalysis analyze_program(formalism::ProgramView<LiftedTag> program);
}

#endif
