// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/lifted/workspaces/facts.hpp"

#include "tyr/datalog/fact_sets.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/declarations.hpp"

namespace tyr::datalog
{

FactsWorkspace<LiftedTag>::FactsWorkspace(formalism::ProgramView<LiftedTag> program, const formalism::Repository& workspace_repository) :
    fact_sets(program, workspace_repository),
    delta_fact_sets(program, workspace_repository),
    repository(&workspace_repository)
{ insert_program_facts(fact_sets, program); }

void FactsWorkspace<LiftedTag>::reset()
{
    clear(fact_sets);
    clear(delta_fact_sets);
}

ConstFactsWorkspace<LiftedTag>::ConstFactsWorkspace(formalism::PredicateListView<formalism::StaticTag> predicates,
                                                    formalism::FunctionListView<formalism::StaticTag> functions,
                                                    formalism::AtomListView<GroundTag, formalism::StaticTag> atoms,
                                                    formalism::FunctionTermValueListView<GroundTag, formalism::StaticTag> fterm_values,
                                                    const formalism::Repository& program_repository) :
    fact_sets(predicates, functions, atoms, fterm_values, program_repository)
{
}

}
