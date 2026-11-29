// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_ANALYSIS_PROGRAM_ANALYSIS_HPP_
#define TYR_FORMALISM_DATALOG_ANALYSIS_PROGRAM_ANALYSIS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/analysis/declarations.hpp"
#include "tyr/formalism/datalog/analysis/variable_domains.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/store.hpp>
#include <vefr/kckp/kckp.hpp>

namespace tyr::formalism::analysis
{

using RuleCompatibilityGraphMap = urd::Store<urd::map<urd::index<formalism::Rule<LiftedTag>>, vefr::kckp::Graph>>;

using ProgramCompatibilityGraphs = RuleCompatibilityGraphMap;

struct ProgramAnalysis
{
    ProgramVariableDomains domains;
    ProgramCompatibilityGraphs compatibility_graphs;
};

}

#endif
