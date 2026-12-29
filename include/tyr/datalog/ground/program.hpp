// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_GROUND_PROGRAM_HPP_
#define TYR_DATALOG_GROUND_PROGRAM_HPP_

#include "tyr/datalog/ground/workspaces/program.hpp"
#include "tyr/formalism/repository.hpp"

namespace tyr::datalog
{

template<>
class Program<GroundTag>
{
public:
    Program(formalism::ProgramView<GroundTag> program, formalism::RepositoryPtr program_repository);

    [[nodiscard]] auto program() const noexcept { return m_const_program_workspace.program; }

    auto& program_repository() noexcept { return *m_program_repository; }

    [[nodiscard]] const auto& program_repository() const noexcept { return *m_program_repository; }

    [[nodiscard]] const auto& const_program_workspace() const noexcept { return m_const_program_workspace; }

private:
    formalism::RepositoryPtr m_program_repository;
    ConstProgramWorkspace<GroundTag> m_const_program_workspace;
};

template<AnnotationPolicyConcept<GroundTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<GroundTag> CP>
ProgramWorkspace<GroundTag, AP, TP, CP>::ProgramWorkspace(Program<GroundTag>& program, AP annotation_policy_, TP tp_, CP cost_policy_) :
    ProgramWorkspace(program.const_program_workspace(), std::move(annotation_policy_), std::move(tp_), std::move(cost_policy_))
{
}

}

#endif
