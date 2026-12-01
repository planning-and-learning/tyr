// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/static_rule_filter.hpp"

#include "tyr/datalog/applicability.hpp"
#include "tyr/formalism/datalog/program_builder.hpp"
#include "tyr/formalism/detail/built_insert_instantiations.hpp"
#include "tyr/formalism/repository.hpp"

namespace tyr::datalog
{

formalism::ProgramView<GroundTag> remove_statically_inapplicable_rules(formalism::ProgramView<GroundTag> program, formalism::Repository& repository)
{
    const auto static_fact_sets = TaggedFactSets<formalism::StaticTag>(program.predicates<formalism::StaticTag>(),
                                                                       program.functions<formalism::StaticTag>(),
                                                                       program.atoms<formalism::StaticTag>(),
                                                                       program.fterm_values<formalism::StaticTag>(),
                                                                       program.context());
    auto mutable_fact_sets = MutableFactSets(program, program.context());
    insert_program_facts(mutable_fact_sets, program);
    const auto fact_sets = FactSets { static_fact_sets, mutable_fact_sets };

    auto builder = formalism::Builder {};
    auto result = formalism::checkout<formalism::Program<GroundTag>>(builder);
    formalism::list_except_rules(program, *result);

    for (const auto rule : program.rules())
        if (is_statically_applicable(rule, fact_sets))
            result->rules.push_back(rule);

    return repository.insert(*result, builder).first;
}

}
