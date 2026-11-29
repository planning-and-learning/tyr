// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/lifted/program.hpp"

#include "tyr/formalism/datalog/analysis/domains.hpp"

namespace tyr::datalog
{

Program<LiftedTag>::Program(formalism::ProgramView<LiftedTag> program, formalism::RepositoryPtr program_repository) :
    m_program(program),
    m_program_repository(std::move(program_repository)),
    m_analysis(formalism::analysis::analyze_program(m_program)),
    m_strata(formalism::analysis::compute_rule_stratification(m_program)),
    m_listeners(formalism::analysis::compute_listeners(m_strata, *m_program_repository)),
    m_const_program_workspace(*this)
{ m_analysis.compatibility_graphs = {}; }

}
