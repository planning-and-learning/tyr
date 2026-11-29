// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/ground/workspaces/facts.hpp"

#include "tyr/formalism/datalog/program_view.hpp"

namespace tyr::datalog
{

FactsWorkspace<GroundTag>::FactsWorkspace(formalism::ProgramView<GroundTag> program, const formalism::Repository& workspace_repository) :
    fact_sets(program, workspace_repository)
{ insert_program_facts(fact_sets, program); }

void FactsWorkspace<GroundTag>::reset() { clear(fact_sets); }

ConstFactsWorkspace<GroundTag>::ConstFactsWorkspace(formalism::PredicateListView<formalism::StaticTag> predicates,
                                                    formalism::FunctionListView<formalism::StaticTag> functions,
                                                    formalism::AtomListView<GroundTag, formalism::StaticTag> atoms,
                                                    formalism::FunctionTermValueListView<GroundTag, formalism::StaticTag> fterm_values,
                                                    const formalism::Repository& program_repository) :
    fact_sets(predicates, functions, atoms, fterm_values, program_repository)
{
}

}
