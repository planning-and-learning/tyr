// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/ground/workspaces/program.hpp"

#include "tyr/datalog/applicability.hpp"
#include "tyr/formalism/expression_properties.hpp"

#include <boost/mp11.hpp>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace tyr::datalog
{
namespace
{
void validate_rules(formalism::ProgramView<GroundTag> program, const FactSets& fact_sets)
{
    for (const auto rule : program.rules())
        if (!is_statically_applicable(rule, fact_sets))
            throw std::invalid_argument("Ground Datalog programs must remove statically inapplicable rules before execution");
}

void validate_program(formalism::ProgramView<GroundTag> program, const FactSets& fact_sets) { validate_rules(program, fact_sets); }

void initialize_dependencies(formalism::ProgramView<GroundTag> program, GroundRuleDependencies& dependencies)
{
    for (const auto rule : program.rules())
    {
        const auto body = rule.body();
        boost::mp11::mp_for_each<MutableTags>(
            [&]<typename F>(F)
            {
                for (const auto literal : body.template literals<F>())
                    if (literal.polarity())
                        dependencies.precondition_to_rules.template get<F>().update(literal.atom().row().index(),
                                                                                    [&](auto& rules, bool) { rules.push_back(rule); });
            });
    }
}
}

ConstProgramWorkspace<GroundTag>::ConstProgramWorkspace(formalism::ProgramView<GroundTag> program_) :
    program(program_),
    facts(program.template predicates<formalism::StaticTag>(),
          program.template functions<formalism::StaticTag>(),
          program.template atoms<formalism::StaticTag>(),
          program.template fterm_values<formalism::StaticTag>(),
          program.context()),
    dependencies(program),
    strata(formalism::analysis::compute_rule_stratification(program))
{
    auto mutable_fact_sets = MutableFactSets(program, program.context());
    insert_program_facts(mutable_fact_sets, program);
    validate_program(program, FactSets { facts.fact_sets, mutable_fact_sets });
    initialize_dependencies(program, dependencies);
}

}
