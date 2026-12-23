// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_DATALOG_TRANSLATOR_COMMON_HPP_
#define TYR_SRC_DATALOG_TRANSLATOR_COMMON_HPP_

#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/translator/rule_mapping.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_builder.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/expression_arity.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/relational/relations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <functional>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <urd/config.hpp>
#include <urd/elements/clone.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

/// What the phases that rewrite rules share.
namespace tyr::datalog::translator
{
namespace relational = formalism::relational;

using Rule = urd::index<formalism::Rule<LiftedTag>>;
using RuleView = formalism::RuleView<LiftedTag>;
using ConditionView = formalism::ConjunctiveConditionView<LiftedTag>;
using Variable = formalism::ParameterPosition;
/// Variables in ascending order.
using Variables = urd::Store<urd::set<Variable>, urd::dense, urd::canonical>;

inline Variables ordered(const urd::Store<urd::set<Variable>>& parameters) { return Variables(parameters.begin(), parameters.end()); }

template<typename View>
Variables variables_of(View view)
{ return ordered(formalism::collect_parameters(view)); }

/// The label of the variable's column in a relation.
inline relational::Label label_of(Variable variable) { return relational::Label(variable.value); }

/// The facts of a static literal over different variables, as a relation over them.
inline relational::Relation relation_of(formalism::LiteralView<LiftedTag, formalism::StaticTag> literal,
                                        const TaggedFactSets<formalism::StaticTag>& static_facts,
                                        ygg::FreeScratchRelations& scratch)
{
    const auto labels = literal.atom().terms() | std::views::transform([](const auto& term) { return label_of(std::get<Variable>(term)); });
    return relational::create(labels, rows(static_facts, literal.atom().predicate()), scratch);
}

/// Creates rules in a repository.
class RuleFactory
{
public:
    explicit RuleFactory(formalism::Repository& repository) : m_repository(&repository) {}

    template<formalism::FactKind F, typename ConditionBuilder>
    void append_literal(ConditionBuilder& condition, const urd::data<formalism::Literal<LiftedTag, F>>& literal)
    { urd::append(urd::builder_of(condition.*formalism::condition_literals_of<ConditionBuilder, F, LiftedTag>, m_builder).elements, literal); }

    template<formalism::FactKind F, typename ConditionBuilder>
    void append_literal(ConditionBuilder& condition, urd::index<formalism::Atom<LiftedTag, F>> atom)
    { append_literal(condition, urd::data<formalism::Literal<LiftedTag, F>>(atom, true)); }

    /// Appends the selected literals of the source.
    template<typename ConditionBuilder, typename Select>
    void append_literals(ConditionBuilder& condition, ConditionView source, Select select)
    {
        formalism::for_each_literal(source,
                                    [&](const auto literal)
                                    {
                                        if (select(literal))
                                            append_literal(condition, urd::record(literal));
                                    });
    }

    template<typename ConditionBuilder>
    void append_numeric_constraints(ConditionBuilder& condition, ConditionView source)
    { urd::extend(urd::builder_of(condition.numeric_constraints, m_builder).elements, source.numeric_constraints()); }

    /// The condition over the variables with the literals that are added.
    template<typename VariableList, typename AddLiterals>
    ConditionView create_condition(const VariableList& variables, AddLiterals add_literals)
    {
        auto condition = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(m_builder);
        for (const auto variable : variables)
            urd::append(condition->variables, m_repository->view(variable.index()));
        add_literals(*condition);
        return m_repository->view(m_repository->insert(*condition, m_builder).first.index());
    }

    /// The rule with the condition, the given rule's cost, and its selected heads.
    template<typename Select>
    RuleView create_rule(ConditionView condition, RuleView source, Select select)
    {
        return create_rule(condition,
                           source.cost(),
                           [&](auto& rule)
                           {
                               formalism::for_each_head(source,
                                                        [&](const auto head)
                                                        {
                                                            if (select(head))
                                                                append_head(rule, head.index());
                                                        });
                           })
            .first;
    }

    RuleView replace_condition(RuleView rule, ConditionView condition)
    {
        return create_rule(condition, rule, [](auto) { return true; });
    }

    template<formalism::FactKind F, typename RuleBuilder>
    void append_head(RuleBuilder& rule, urd::index<formalism::Atom<LiftedTag, F>> atom)
    { urd::append(rule.*formalism::heads_of<RuleBuilder, F>, m_repository->view(atom)); }

    /// The rule with the heads that are added, and whether it is new.
    template<typename AddHeads>
    std::pair<RuleView, bool> create_rule(ConditionView condition, formalism::RuleCostView<LiftedTag> cost, AddHeads add_heads)
    {
        auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(m_builder);
        urd::extend(rule->variables, condition.variables());
        rule->body = condition;
        rule->cost = cost;
        add_heads(*rule);
        const auto [view, inserted] = m_repository->insert(*rule, m_builder);
        return { m_repository->view(view.index()), inserted };
    }

    /// Adds a static predicate that holds for the rows of the relation to the program.
    template<typename ProgramBuilder>
    urd::index<formalism::Predicate<formalism::StaticTag>>
    create_static_predicate(ProgramBuilder& program, std::string name, const relational::Relation& relation)
    {
        auto data = formalism::checkout<formalism::Predicate<formalism::StaticTag>>(m_builder);
        data->name = std::move(name);
        data->arity = relational::labels(relation).size();
        const auto predicate = m_repository->view(m_repository->insert(*data, m_builder).first.index());
        urd::append(program.static_predicates, predicate);
        for (const auto& values : relation->view().rows())
        {
            auto row = formalism::checkout<ygg::Row<formalism::Predicate<formalism::StaticTag>>>(m_builder);
            row->relation = predicate;
            ygg::with_values(values, [&](const auto& objects) { row->values.assign(std::ranges::begin(objects), std::ranges::end(objects)); });
            auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::StaticTag>>(m_builder);
            atom->row = m_repository->insert(*row, m_builder).first;
            urd::append(program.static_atoms, m_repository->insert(*atom, m_builder).first);
        }
        return predicate.index();
    }

    /// The rule p(kept) <- condition without a cost. The name of p says what it stands for, so that equal projections are one rule.
    std::pair<RuleView, bool> create_projection(ConditionView condition, const Variables& kept)
    {
        auto name = "__tyr_projection_" + std::to_string(condition.index().value);
        for (const auto variable : kept)
            name += "_" + std::to_string(variable.value);
        auto predicate = formalism::checkout<formalism::Predicate<formalism::DerivedTag>>(m_builder);
        predicate->name = std::move(name);
        predicate->arity = kept.size();
        const auto new_predicate = m_repository->insert(*predicate, m_builder).first.index();

        const auto terms = kept | std::views::transform([](const auto variable) { return formalism::Term(variable); });
        const auto head = create_atom<formalism::DerivedTag>(new_predicate, condition.variables(), terms);
        auto no_cost = formalism::checkout<formalism::RuleCost<LiftedTag>>(m_builder);
        return create_rule(condition, m_repository->insert(*no_cost, m_builder).first, [&](auto& rule) { append_head(rule, head); });
    }

    template<formalism::FactKind F, typename VariableList, typename Terms>
    urd::index<formalism::Atom<LiftedTag, F>> create_atom(urd::index<formalism::Predicate<F>> predicate, const VariableList& variables, const Terms& terms)
    {
        auto parameters = formalism::checkout<formalism::Parameters>(m_builder);
        for (const auto variable : variables)
            urd::append(parameters->variables, m_repository->view(variable.index()));
        auto atom = formalism::checkout<formalism::Atom<LiftedTag, F>>(m_builder);
        atom->parameters = m_repository->view(m_repository->insert(*parameters, m_builder).first.index());
        atom->predicate = m_repository->view(predicate);
        for (const auto& term : terms)
            urd::assign(atom->terms.emplace_back(), term);
        return m_repository->insert(*atom, m_builder).first.index();
    }

    formalism::VariableView create_variable(std::string name)
    {
        auto variable = formalism::checkout<formalism::Variable>(m_builder);
        variable->name = std::move(name);
        return m_repository->view(m_repository->insert(*variable, m_builder).first.index());
    }

private:
    formalism::Repository* m_repository;
    formalism::Builder m_builder;
};

/// Whether the rule has heads, no numeric constraints, and a cost without variables.
inline bool can_split(RuleView rule)
{
    // ponytail: a cost term over the rule's variables keeps the rule whole; renumber the terms to split it too.
    auto cost_parameters = urd::Store<urd::set<Variable>> {};
    for (const auto term : rule.cost().terms())
        formalism::collect_parameters(term, cost_parameters);
    return !(rule.fluent_heads().empty() && rule.derived_heads().empty()) && rule.body().numeric_constraints().empty() && cost_parameters.empty();
}

/// The program's own static facts, read through a repository that has them.
inline TaggedFactSets<formalism::StaticTag> static_facts_of(formalism::ProgramView<LiftedTag> program, const formalism::Repository& repository)
{
    auto result = TaggedFactSets<formalism::StaticTag>(program, repository);
    insert_program_facts(result, program);
    return result;
}

/// The program with rewrite(rule, output) in place of each rule, if it is one. The output is a program's builder, which can get more symbols and facts.
template<typename Rewrite>
RewrittenProgram rewrite_rules(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository, Rewrite rewrite)
{
    auto builder = formalism::Builder {};
    auto output = formalism::checkout<formalism::Program<LiftedTag>>(builder);
    formalism::list_except_rules(program, *output);
    auto rules = RuleMapping {};
    for (const auto rule : program.rules())
        if (const std::optional<RuleView> rewritten = rewrite(rule, *output))
        {
            urd::append(output->rules, *rewritten);
            rules.emplace(rule.index(), rewritten->index());
        }
    return { repository.insert(*output, builder).first, std::move(rules) };
}

}

#endif
