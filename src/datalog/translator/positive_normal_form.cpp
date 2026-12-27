// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/translator/positive_normal_form.hpp"

#include "common.hpp"

#include <boost/mp11.hpp>
#include <fmt/format.h>
#include <urd/repr/graphs/csr_graph.hpp>
#include <vefr/algorithms.hpp>

namespace tyr::datalog
{
namespace
{
using GroundRuleView = formalism::RuleView<GroundTag>;
using RuleBuilder = urd::builder<formalism::Rule<GroundTag>, formalism::Repository>;
using BodyBuilder = urd::builder<formalism::RuleBody<GroundTag>, formalism::Repository>;
using DerivedAtom = urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>;
using ProgramBuilder = urd::builder<formalism::Program<GroundTag>, formalism::Repository>;

/// The recursions of the program: the strongly connected components of its derived atoms, with an edge from each rule's
/// head to each derived atom of its body.
auto compute_recursions(formalism::ProgramView<GroundTag> program)
{
    using Edge = std::pair<DerivedAtom, DerivedAtom>;
    using DependencyGraph = urd::Store<urd::graph<DerivedAtom>, urd::frozen>;

    auto edges = urd::Sequence<Edge> {};
    for (const auto rule : program.rules())
        for (const auto head : rule.derived_heads())
            for (const auto literal : rule.body().literals(formalism::DerivedTag {}))
                edges.emplace_back(head.index(), literal.atom().index());
    const auto num_atoms = program.context().template size<formalism::Atom<GroundTag, formalism::DerivedTag>>();
    return vefr::strong_components(DependencyGraph(urd::graph_data<Edge> { num_atoms, edges })).component;
}

class Translator
{
public:
    Translator(formalism::ProgramView<GroundTag> program, formalism::Repository& repository) :
        m_source(program),
        m_repository(&repository),
        m_recursions(compute_recursions(program)),
        m_program(formalism::checkout<formalism::Program<GroundTag>>(m_builder))
    {
        for (const auto rule : program.rules())
            for (const auto head : rule.derived_heads())
                m_rules_of[head.index()].push_back(rule);
    }

    PositiveNormalForm translate(std::span<const GroundRuleView> delete_rules)
    {
        auto rules = PositiveNormalForm::RuleMapping {};
        auto deletes = PositiveNormalForm::RuleMapping {};

        formalism::list_except_rules(m_source, *m_program);
        if (const auto goal = m_source.goal())
        {
            auto body = formalism::checkout<formalism::RuleBody<GroundTag>>(m_builder);
            append_condition(*body, *goal);
            urd::assign(m_program->goal, m_repository->insert(*body, m_builder).first);
        }
        for (const auto rule : m_source.rules())
            rules.emplace(rule.index(),
                          add_rule(
                              rule.cost(),
                              [&](BodyBuilder& body) { append_condition(body, rule.body()); },
                              [&](RuleBuilder& result)
                              {
                                  urd::extend(result.fluent_heads, rule.fluent_heads());
                                  urd::extend(result.derived_heads, rule.derived_heads());
                              }));

        // Its rules may need the complements of further atoms.
        while (!m_open.empty())
        {
            const auto atom = m_open.back();
            m_open.pop_back();
            add_complement_rules(atom);
        }

        // Now every fluent atom that needs a complement has one.
        for (const auto rule : delete_rules)
            if (std::ranges::any_of(rule.fluent_heads(), [&](const auto head) { return m_fluent_complements.contains(head.index()); }))
                deletes.emplace(rule.index(),
                                add_rule(
                                    rule.cost(),
                                    [&](BodyBuilder& body) { append_condition(body, rule.body()); },
                                    [&](RuleBuilder& result)
                                    {
                                        for (const auto head : rule.fluent_heads())
                                            if (const auto it = m_fluent_complements.find(head.index()); it != m_fluent_complements.end())
                                                urd::append(result.fluent_heads, urd::resolve(it->second, *m_repository));
                                    }));

        return { m_repository->insert(*m_program, m_builder).first,
                 std::move(rules),
                 std::move(deletes),
                 std::move(m_fluent_complements),
                 std::move(m_derived_complements) };
    }

private:
    /// Appends that `atom` holds (`polarity`), or that it does not. A static atom needs no complement: no rule derives it.
    template<formalism::FactKind F>
    void append_literal(BodyBuilder& body, formalism::AtomView<GroundTag, F> atom, bool polarity)
    {
        using Literal = urd::data<formalism::Literal<GroundTag, F>>;
        auto& literals = body.*formalism::rule_body_literals_of<BodyBuilder, F>;
        if constexpr (std::same_as<F, formalism::StaticTag>)
            urd::append(literals, Literal(atom.index(), polarity));
        else
            urd::append(literals, Literal(polarity ? atom.index() : complement(atom), true));
    }

    void append_condition(BodyBuilder& body, formalism::RuleBodyView<GroundTag> condition)
    {
        boost::mp11::mp_for_each<formalism::StaticFluentDerivedTags>(
            [&](auto kind)
            {
                for (const auto literal : condition.literals(kind))
                    append_literal(body, literal.atom(), literal.polarity());
            });
    }

    template<typename AppendBody, typename AppendHeads>
    urd::index<formalism::Rule<GroundTag>> add_rule(formalism::RuleCostView<GroundTag> cost, AppendBody append_body, AppendHeads append_heads)
    {
        auto rule = formalism::checkout<formalism::Rule<GroundTag>>(m_builder);
        append_body(urd::builder_of(rule->body, m_builder));
        append_heads(*rule);
        rule->cost = cost;
        const auto result = m_repository->insert(*rule, m_builder).first;
        urd::append(m_program->rules, result);  // the program's insert drops a repeated one: its rules are sorted and unique
        return result.index();
    }

    /// Adds the rule `head` <- what `append_body` appends, without a cost.
    template<typename AppendBody>
    void add_derived_rule(DerivedAtom head, AppendBody append_body)
    {
        auto no_cost = formalism::checkout<formalism::RuleCost<GroundTag>>(m_builder);
        add_rule(m_repository->insert(*no_cost, m_builder).first,
                 append_body,
                 [&](RuleBuilder& rule) { urd::append(rule.derived_heads, urd::resolve(head, *m_repository)); });
    }

    /// not-p <- fails-1, ..., fails-k over the rules of p, and fails-i <- not-l for each condition l of the i-th.
    void add_complement_rules(DerivedAtom atom)
    {
        const auto view = urd::resolve(atom, *m_repository);
        auto failures = urd::Sequence<DerivedAtom> {};
        if (const auto it = m_rules_of.find(atom); it != m_rules_of.end())
            for (const auto rule : it->second)
            {
                const auto failure = create_atom(view, fmt::format("@fails_{}_", failures.size()));
                failures.push_back(failure);
                add_failure_rules(atom, failure, rule.body());
            }
        add_derived_rule(m_derived_complements.at(atom),
                         [&](BodyBuilder& body)
                         {
                             for (const auto failure : failures)
                                 append_literal(body, urd::resolve(failure, *m_repository), true);
                         });
    }

    void add_failure_rules(DerivedAtom atom, DerivedAtom failure, formalism::RuleBodyView<GroundTag> condition)
    {
        const auto is_recursive = [&](const auto literal) { return m_recursions[literal.atom().index()] == m_recursions[atom]; };
        if (!condition.numeric_constraints().empty() || std::ranges::any_of(condition.literals(formalism::DerivedTag {}), is_recursive))
        {
            add_derived_rule(failure, [](BodyBuilder&) {});
            return;
        }
        boost::mp11::mp_for_each<formalism::StaticFluentDerivedTags>(
            [&](auto kind)
            {
                for (const auto literal : condition.literals(kind))
                    add_derived_rule(failure, [&](BodyBuilder& body) { append_literal(body, literal.atom(), !literal.polarity()); });
            });
    }

    urd::index<formalism::Atom<GroundTag, formalism::FluentTag>> complement(formalism::AtomView<GroundTag, formalism::FluentTag> atom)
    {
        if (const auto it = m_fluent_complements.find(atom.index()); it != m_fluent_complements.end())
            return it->second;
        return m_fluent_complements.emplace(atom.index(), create_atom(atom, "@not_")).first->second;
    }

    DerivedAtom complement(formalism::AtomView<GroundTag, formalism::DerivedTag> atom)
    {
        if (const auto it = m_derived_complements.find(atom.index()); it != m_derived_complements.end())
            return it->second;
        m_open.push_back(atom.index());
        return m_derived_complements.emplace(atom.index(), create_atom(atom, "@not_")).first->second;
    }

    /// The atom over the objects of `atom` whose predicate, the program's too, is named `prefix` and the name of its.
    template<formalism::FactKind F>
    urd::index<formalism::Atom<GroundTag, F>> create_atom(formalism::AtomView<GroundTag, F> atom, std::string_view prefix)
    {
        auto predicate = formalism::checkout<formalism::Predicate<F>>(m_builder);
        predicate->name = urd::flat_string { fmt::format("{}{}", prefix, atom.predicate().name().str()) };
        predicate->arity = atom.predicate().arity();
        const auto relation = m_repository->insert(*predicate, m_builder).first;
        urd::append((*m_program).*formalism::program_predicates_of<ProgramBuilder, F>, relation);

        auto row = formalism::checkout<ygg::Row<formalism::Predicate<F>>>(m_builder);
        row->relation = relation;
        for (const auto value : atom.row().values())
            row->values.push_back(value);
        auto result = formalism::checkout<formalism::Atom<GroundTag, F>>(m_builder);
        result->row = m_repository->insert(*row, m_builder).first;
        return m_repository->insert(*result, m_builder).first.index();
    }

    formalism::ProgramView<GroundTag> m_source;
    formalism::Repository* m_repository;
    decltype(compute_recursions(std::declval<formalism::ProgramView<GroundTag>>())) m_recursions;
    urd::Map<DerivedAtom, urd::Sequence<GroundRuleView>> m_rules_of;
    formalism::Builder m_builder;
    decltype(formalism::checkout<formalism::Program<GroundTag>>(std::declval<formalism::Builder&>())) m_program;
    Complements<formalism::FluentTag> m_fluent_complements;
    Complements<formalism::DerivedTag> m_derived_complements;
    urd::Sequence<DerivedAtom> m_open;  ///< The derived atoms whose complements have no rules yet.
};
}

PositiveNormalForm to_positive_normal_form(formalism::ProgramView<GroundTag> program,
                                           std::span<const formalism::RuleView<GroundTag>> delete_rules,
                                           formalism::Repository& repository)
{ return Translator(program, repository).translate(delete_rules); }

}
