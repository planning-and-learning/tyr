// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/ground/program.hpp"

namespace tyr::datalog
{

Program<GroundTag>::Program(formalism::ProgramView<GroundTag> program, formalism::RepositoryPtr program_repository) :
    m_program_repository(std::move(program_repository)),
    m_const_program_workspace(program)
{
}

}
