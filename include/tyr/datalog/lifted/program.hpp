// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_PROGRAM_HPP_
#define TYR_DATALOG_LIFTED_PROGRAM_HPP_

#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/formalism/datalog/analysis/listeners.hpp"
#include "tyr/formalism/datalog/analysis/program_analysis.hpp"
#include "tyr/formalism/datalog/analysis/stratification.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/repository.hpp"

namespace tyr::datalog
{

template<>
class Program<LiftedTag>
{
public:
    Program(formalism::ProgramView<LiftedTag> program, formalism::RepositoryPtr program_repository);

    [[nodiscard]] auto program() const noexcept { return m_program; }

    [[nodiscard]] const auto& program_repository() const noexcept { return *m_program_repository; }

    [[nodiscard]] const auto& domains() const noexcept { return m_analysis.domains; }

    [[nodiscard]] const auto& strata() const noexcept { return m_strata; }

    [[nodiscard]] const auto& listeners() const noexcept { return m_listeners; }

    [[nodiscard]] const auto& const_program_workspace() const noexcept { return m_const_program_workspace; }

private:
    friend struct ConstProgramWorkspace<LiftedTag>;

    formalism::ProgramView<LiftedTag> m_program;
    formalism::RepositoryPtr m_program_repository;
    formalism::analysis::ProgramAnalysis m_analysis;
    formalism::analysis::RuleStrata<LiftedTag> m_strata;
    formalism::analysis::ListenerStrata m_listeners;
    ConstProgramWorkspace<LiftedTag> m_const_program_workspace;
};

}

#endif
