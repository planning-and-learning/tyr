// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/translator/restrict_variables.hpp"

#include "common.hpp"

namespace tyr::datalog
{
using namespace translator;

namespace
{
/// The objects that the static literals over several variables admit at each variable.
auto domains_of(RuleView rule, const TaggedFactSets<formalism::StaticTag>& static_facts, ygg::FreeScratchRelations& scratch)
{
    auto result = urd::Store<urd::map<Variable, relational::Relation>, urd::sorted> {};
    for (const auto literal : rule.body().template literals<formalism::StaticTag>())
        if (const auto variables = variables_of(literal); literal.polarity() && variables.size() > 1)
        {
            const auto relation = relation_of(literal, static_facts, scratch);
            for (const auto variable : variables)
            {
                auto domain = relational::project(relation, std::array { label_of(variable) }, scratch);
                if (const auto it = result.find(variable); it == result.end())
                    result.emplace(variable, std::move(domain));
                else
                    it->second = relational::join(it->second, domain, scratch);
            }
        }
    return result;
}
}

RewrittenProgram restrict_variables(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository)
{
    auto factory = RuleFactory(repository);
    const auto static_facts = static_facts_of(program, repository);
    auto scratch = ygg::FreeScratchRelations {};
    // Equal sets of objects share a predicate, so that equal projections stay equal.
    auto predicates = urd::Store<urd::map<urd::Store<urd::sequence<ygg::uint_t>>, urd::index<formalism::Predicate<formalism::StaticTag>>>, urd::sorted> {};

    return rewrite_rules(program,
                         repository,
                         [&](RuleView rule, auto& output)
                         {
                             const auto domains = domains_of(rule, static_facts, scratch);
                             if (domains.empty() || !can_split(rule))
                                 return rule;

                             const auto restrict = [&](auto& condition)
                             {
                                 factory.append_literals(condition, rule.body(), [](auto) { return true; });
                                 for (const auto& [variable, domain] : domains)
                                 {
                                     const auto [it, inserted] = predicates.try_emplace(relational::values(domain));
                                     if (inserted)
                                         it->second = factory.create_static_predicate(output, "__tyr_domain_" + std::to_string(predicates.size() - 1), domain);
                                     factory.append_literal(condition,
                                                            factory.create_atom(it->second, rule.variables(), std::array { formalism::Term(variable) }));
                                 }
                             };
                             return factory.replace_condition(rule, factory.create_condition(rule.variables(), restrict));
                         });
}

}
