// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/translator/decompose_static_literals.hpp"

#include "common.hpp"

namespace tyr::datalog
{
namespace
{
using namespace translator;

using StaticLiteral = formalism::LiteralView<LiftedTag, formalism::StaticTag>;
using StaticAtom = urd::index<formalism::Atom<LiftedTag, formalism::StaticTag>>;
using StaticAtoms = urd::Store<urd::sequence<StaticAtom>>;

/// The bindings of the variables under which the atom is a fact.
relational::Relation match(formalism::AtomView<LiftedTag, formalism::StaticTag> atom,
                           const Variables& variables,
                           const TaggedFactSets<formalism::StaticTag>& static_facts,
                           ygg::FreeScratchRelations& scratch)
{
    // The first column of a variable has its label, and each other column one that no variable has.
    const auto terms = atom.terms();
    const auto num_variables = atom.parameters().variables().size();
    auto labels = urd::Store<urd::sequence<relational::Label>> {};
    for (const auto& term : terms)
    {
        const auto* variable = std::get_if<Variable>(&term);
        const auto is_first = variable && std::ranges::find(labels, label_of(*variable)) == labels.end();
        labels.push_back(is_first ? label_of(*variable) : relational::Label(static_cast<ygg::uint_t>(num_variables + labels.size())));
    }

    auto result = relational::create(labels, rows(static_facts, atom.predicate()), scratch);
    for (size_t i = 0; const auto& term : terms)
    {
        if (const auto* variable = std::get_if<Variable>(&term); !variable)
            result = relational::select_equal_value(result, labels[i], std::get<formalism::ObjectView>(term).index(), scratch);
        else if (labels[i] != label_of(*variable))
            result = relational::select_equal_columns(result, label_of(*variable), labels[i], scratch);
        ++i;
    }
    return relational::project(result, variables | std::views::transform(label_of), scratch);
}

/// Whether two columns determine the others, each of which even one of the two determines. The relation is then the join of its projections to pairs of
/// columns: the pair of the two fixes a row, and the pairs with one of them the rest of it.
bool is_determined_by_pairs(const relational::Relation& relation, ygg::FreeScratchRelations& scratch)
{
    const auto labels = relational::labels(relation);
    const auto num_rows = [&](const auto... columns) { return relational::size(relational::project(relation, std::array { columns... }, scratch)); };
    const auto determines = [&](const auto lhs, const auto rhs) { return lhs == rhs || num_rows(lhs, rhs) == num_rows(lhs); };

    for (const auto a : labels)
        for (const auto b : labels)
            if (a < b && num_rows(a, b) == relational::size(relation)
                && std::ranges::all_of(labels, [&](const auto c) { return determines(a, c) || determines(b, c); }))
                return true;
    return false;
}

using ProgramBuilder = urd::builder<formalism::Program<LiftedTag>, formalism::Repository>;

class Decomposer
{
public:
    Decomposer(RuleFactory& factory, const TaggedFactSets<formalism::StaticTag>& static_facts) : m_factory(&factory), m_static_facts(&static_facts) {}

    /// The atoms that replace a static literal, none if it stays.
    const StaticAtoms& decompose(StaticLiteral literal, ProgramBuilder& output)
    {
        const auto [it, inserted] = m_decompositions.try_emplace(urd::record(literal));
        if (inserted)
            it->second = compute(literal, output);
        return it->second;
    }

private:
    StaticAtoms compute(StaticLiteral literal, ProgramBuilder& output)
    {
        const auto variables = variables_of(literal);
        const auto are_different = literal.atom().terms().size() == variables.size();
        if (!literal.polarity() || variables.empty() || (are_different && variables.size() <= 2))
            return {};

        const auto relation = match(literal.atom(), variables, *m_static_facts, m_scratch);
        if (variables.size() > 2 && is_determined_by_pairs(relation, m_scratch))
        {
            const auto labels = relational::labels(relation);
            auto result = StaticAtoms {};
            for (auto second = labels.begin(); second != labels.end(); ++second)
                for (auto first = labels.begin(); first != second; ++first)
                    result.push_back(create_atom(relational::project(relation, std::array { *first, *second }, m_scratch), literal, output));
            return result;
        }
        return are_different ? StaticAtoms {} : StaticAtoms { create_atom(relation, literal, output) };
    }

    /// The atom of a new predicate that holds for the relation, over the variables of its columns.
    StaticAtom create_atom(const relational::Relation& relation, StaticLiteral literal, ProgramBuilder& output)
    {
        const auto predicate = m_factory->create_static_predicate(output, "__tyr_static_projection_" + std::to_string(m_num_predicates++), relation);
        const auto terms = relational::labels(relation) | std::views::transform([](const auto label) { return formalism::Term(Variable(label.value)); });
        return m_factory->create_atom(predicate, literal.atom().parameters().variables(), terms);
    }

    RuleFactory* m_factory;
    const TaggedFactSets<formalism::StaticTag>* m_static_facts;
    ygg::FreeScratchRelations m_scratch;
    size_t m_num_predicates = 0;
    urd::Store<urd::map<urd::data<formalism::Literal<LiftedTag, formalism::StaticTag>>, StaticAtoms>> m_decompositions;
};

}

RewrittenProgram decompose_static_literals(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository)
{
    auto factory = RuleFactory(repository);
    const auto static_facts = static_facts_of(program, repository);
    auto decomposer = Decomposer(factory, static_facts);
    return rewrite_rules(program,
                         repository,
                         [&](RuleView rule, ProgramBuilder& output)
                         {
                             const auto literals = rule.body().template literals<formalism::StaticTag>();
                             if (std::ranges::all_of(literals, [&](const auto literal) { return decomposer.decompose(literal, output).empty(); }))
                                 return rule;

                             const auto decompose = [&](auto& condition)
                             {
                                 factory.append_literals(condition,
                                                         rule.body(),
                                                         [&]<formalism::FactKind F>(const formalism::LiteralView<LiftedTag, F> literal)
                                                         {
                                                             if constexpr (std::same_as<F, formalism::StaticTag>)
                                                                 return decomposer.decompose(literal, output).empty();
                                                             else
                                                                 return true;
                                                         });
                                 for (const auto literal : literals)
                                     for (const auto atom : decomposer.decompose(literal, output))
                                         factory.append_literal(condition, atom);
                                 factory.append_numeric_constraints(condition, rule.body());
                             };
                             return factory.replace_condition(rule, factory.create_condition(rule.body().variables(), decompose));
                         });
}

}
