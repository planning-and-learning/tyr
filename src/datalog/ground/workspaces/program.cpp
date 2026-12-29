// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/ground/workspaces/program.hpp"

#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/ground/rule_instance.hpp"
#include "tyr/datalog/rule_evaluation.hpp"
#include "tyr/formalism/expression_properties.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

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
        dependencies.precondition_to_rules.for_each_tag(
            [&](auto kind, auto& waiting_rules)
            {
                for (const auto literal : body.literals(kind))
                    if (literal.polarity())
                        waiting_rules.update(literal.atom().row().index(), [&](auto& rules, bool) { rules.push_back(rule); });
            });
    }
}
}

GroundRuleEffects::GroundRuleEffects(formalism::ProgramView<GroundTag> program, const FactSets& fact_sets) :
    m_costs(formalism::rule_index_bound(program.rules()))
{
    m_heads.for_each_tag(
        [&]<typename F>(F kind, auto& heads)
        {
            auto lengths = urd::Sequence<std::size_t>(m_costs.size());
            for (const auto rule : program.rules())
                lengths[rule.index().value] = rule.heads(kind).size();
            heads = Heads<F>(urd::row_lengths(lengths));
            for (const auto rule : program.rules())
                std::ranges::transform(rule.heads(kind), heads[rule.index().value].begin(), [](const auto head) { return head.row().index(); });
        });
    for (const auto rule : program.rules())
        m_costs[rule.index().value] = rule_evaluation_detail::edge_cost(RuleInstance<GroundTag>(rule), fact_sets);
}

ConstProgramWorkspace<GroundTag>::ConstProgramWorkspace(formalism::ProgramView<GroundTag> program_) :
    program(program_),
    facts(program.predicates(formalism::StaticTag {}),
          program.functions(formalism::StaticTag {}),
          program.atoms(formalism::StaticTag {}),
          program.fterm_values(formalism::StaticTag {}),
          program.context()),
    dependencies(program),
    effects(program, FactSets { facts.fact_sets, MutableFactSets(program, program.context()) }),
    strata(formalism::analysis::compute_rule_stratification(program))
{
    auto mutable_fact_sets = MutableFactSets(program, program.context());
    insert_program_facts(mutable_fact_sets, program);
    validate_program(program, FactSets { facts.fact_sets, mutable_fact_sets });
    initialize_dependencies(program, dependencies);
}

}
