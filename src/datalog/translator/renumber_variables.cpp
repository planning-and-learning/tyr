// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/translator/renumber_variables.hpp"

#include "common.hpp"
#include "tyr/formalism/unification/apply_substitution.hpp"
#include "tyr/formalism/unification/substitution.hpp"
#include "tyr/formalism/unification/term_operations.hpp"

#include <cassert>

namespace tyr::datalog
{
using namespace translator;

namespace
{
using SourceBinding = RuleSplitting::SourceBinding;
using MainSourceBinding = RuleSplitting::MainSourceBinding;
using formalism::unification::apply_substitution;
using Renumbering = formalism::unification::SubstitutionFunction<formalism::Term>;

auto predicate_of(RuleView projection) { return projection.template heads<formalism::DerivedTag>().front().predicate(); }

/// The new predicate of a projection, and where its rule binds the source rule's variables.
struct Projection
{
    urd::index<formalism::Predicate<formalism::DerivedTag>> predicate;
    SourceBinding source_binding;
};

/// The projections of a split by their old predicates.
using Projections = urd::Store<urd::map<urd::index<formalism::Predicate<formalism::DerivedTag>>, Projection>>;

/// A body over its own variables, with the numbers that replace those of the source rule.
struct Body
{
    ConditionView condition;
    Renumbering renumbering;
    SourceBinding source_binding;
};

/// Rewrites rules over their own variables only: the solver enumerates every variable of a rule.
class Renumberer
{
public:
    explicit Renumberer(formalism::Repository& repository) : m_repository(&repository), m_factory(repository) {}

    std::pair<RuleView, SourceBinding> renumber_main_rule(RuleView rule, const Projections& projections)
    {
        auto body = renumber_body(rule, projections);
        const auto add_heads = [&](auto& data)
        { formalism::for_each_head(rule, [&](const auto head) { m_factory.append_head(data, renumber(head, head.predicate().index(), body)); }); };
        return { m_factory.create_rule(body.condition, m_repository->view(rule.cost().index()), add_heads).first, std::move(body.source_binding) };
    }

    /// The projection rule, whether it is new, and its source binding.
    std::tuple<RuleView, bool, SourceBinding> renumber_projection(RuleView rule, const Projections& projections)
    {
        auto body = renumber_body(rule, projections);
        auto kept = Variables {};
        for (const auto variable : formalism::collect_head_parameters(rule))
            kept.insert(formalism::unification::parameter(apply_substitution(formalism::Term(variable), body.renumbering)));
        const auto [projection, inserted] = m_factory.create_projection(body.condition, kept);
        return { projection, inserted, std::move(body.source_binding) };
    }

private:
    /// Numbers the variables of the rule's body consecutively, and names them by number, so that equal bodies of different source rules are the same.
    Body renumber_body(RuleView rule, const Projections& projections)
    {
        const auto old_variables = variables_of(rule.body());
        auto variables = urd::Store<urd::sequence<formalism::VariableView>> {};
        auto body = Body { rule.body(), Renumbering(urd::Store<urd::sequence<Variable>>(old_variables.begin(), old_variables.end())), {} };
        for (const auto variable : old_variables)
        {
            body.renumbering[variable] = formalism::Term(Variable(variables.size()));
            body.source_binding.source_positions.push_back(variable.value);
            variables.push_back(m_factory.create_variable("?__tyr_" + std::to_string(variables.size())));
        }
        const auto add_literals = [&](auto& data)
        {
            formalism::for_each_literal(rule.body(),
                                        [&]<formalism::FactKind F>(const formalism::LiteralView<LiftedTag, F> literal)
                                        {
                                            const auto append = [&](const auto predicate)
                                            {
                                                const auto atom = renumber(literal.atom(), predicate, variables, body.renumbering);
                                                m_factory.append_literal(data, urd::data<formalism::Literal<LiftedTag, F>>(atom, literal.polarity()));
                                                return atom;
                                            };
                                            const auto predicate = literal.atom().predicate().index();
                                            if constexpr (std::same_as<F, formalism::DerivedTag>)
                                                if (const auto it = projections.find(predicate); it != projections.end())
                                                {
                                                    body.source_binding.projections.push_back({ append(it->second.predicate), it->second.source_binding });
                                                    return;
                                                }
                                            append(predicate);
                                        });
        };
        body.condition = m_factory.create_condition(variables, add_literals);
        return body;
    }

    template<formalism::FactKind F>
    auto renumber(formalism::AtomView<LiftedTag, F> atom, urd::index<formalism::Predicate<F>> predicate, const Body& body)
    { return renumber(atom, predicate, body.condition.variables(), body.renumbering); }

    template<formalism::FactKind F, typename VariableList>
    auto renumber(formalism::AtomView<LiftedTag, F> atom,
                  urd::index<formalism::Predicate<F>> predicate,
                  const VariableList& variables,
                  const Renumbering& renumbering)
    {
        const auto terms =
            atom.terms()
            | std::views::transform([&](const auto& term) { return apply_substitution(urd::detail::as_member<formalism::Term>(term), renumbering); });
        return m_factory.create_atom<F>(predicate, variables, terms);
    }

    formalism::Repository* m_repository;
    RuleFactory m_factory;
};
}

RenumberedProgram
renumber_variables(formalism::ProgramView<LiftedTag> program, const urd::Store<urd::sequence<RuleSplit>>& splits, formalism::Repository& repository)
{
    assert(splits.size() == program.rules().size());
    auto builder = formalism::Builder {};
    auto result = formalism::checkout<formalism::Program<LiftedTag>>(builder);
    formalism::list_except_rules(program, *result);
    auto splitting = RuleSplitting {};
    auto renumberer = Renumberer(repository);
    for (auto next = splits.begin(); const auto source : program.rules())
    {
        const auto& split = *next++;
        // A projection only uses earlier ones.
        auto projections = Projections {};
        for (const auto projection : split.projections)
        {
            auto [rule, inserted, source_binding] = renumberer.renumber_projection(projection, projections);
            projections.emplace(predicate_of(projection).index(), Projection { predicate_of(rule).index(), std::move(source_binding) });
            if (inserted)
            {
                urd::append(result->derived_predicates, predicate_of(rule));
                urd::append(result->rules, rule);
            }
        }

        auto rules = urd::Store<urd::sequence<Rule>> {};
        if (split.projections.empty())
            rules.push_back(source.index());
        else
            for (const auto main_rule : split.main_rules)
            {
                auto [rule, source_binding] = renumberer.renumber_main_rule(main_rule, projections);
                // The action of another source rule with the same rule achieves its heads as well.
                if (splitting.source_bindings.emplace(rule.index(), MainSourceBinding { source.variables().size(), std::move(source_binding) }).second)
                    rules.push_back(rule.index());
            }
        for (const auto rule : rules)
            urd::append(result->rules, repository.view(rule));
        splitting.rules.emplace(source.index(), std::move(rules));
    }

    return { repository.insert(*result, builder).first, std::move(splitting) };
}

}
