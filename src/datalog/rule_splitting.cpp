/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "tyr/datalog/rule_splitting.hpp"

#include "tyr/datalog/fact_sets.hpp"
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
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_index.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/unification/match.hpp"
#include "tyr/formalism/unification/term_operations.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <limits>
#include <functional>
#include <map>
#include <tuple>
#include <boost/mp11.hpp>
#include <optional>
#include <string>
#include <urd/config.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::datalog
{
namespace
{
/// Splits the rules of a program: the costs of a binding are sums or maxima over its preconditions, and the projected
/// preconditions share no variable with the rest of the rule except the projection's, so the minimal costs are unchanged.
/// Literals keep the source rule's parameter positions until a rule is emitted.
class Splitter
{
public:
    using StaticLiteral = urd::index<formalism::Literal<LiftedTag, formalism::StaticTag>>;
    using FluentLiteral = urd::index<formalism::Literal<LiftedTag, formalism::FluentTag>>;
    using DerivedLiteral = urd::index<formalism::Literal<LiftedTag, formalism::DerivedTag>>;
    /// The heads of kind F of a rule.
    template<typename F>
    using Heads = urd::Store<urd::sequence<urd::index<formalism::Atom<LiftedTag, F>>>>;
    using RuleHeads = MutableFamily<Heads>;

    Splitter(urd::builder<formalism::Program<LiftedTag>, formalism::Repository>& program,
             RuleSplitting& splitting,
             formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
             const TaggedFactSets<formalism::StaticTag>& static_facts,
             bool head_groups) :
        m_program(&program),
        m_splitting(&splitting),
        m_context(&context),
        m_static_facts(&static_facts),
        m_head_groups(head_groups)
    {
    }

    /// The main rules of the rule with the given parts in the destination repository, or none if nothing can be projected.
    /// The projection rules that they use are added to the program. Each group of heads with the same parameters gets a main
    /// rule that projects away the variables its heads do not use; a group whose main rule keeps a subset of another's
    /// variables joins that one, since its heads come at no further cost there. A rule with one group, or with a variable
    /// that no precondition uses, keeps all its heads and projects the variables that no head uses.
    urd::flat_vector<RuleSplitting::Rule> split(formalism::RuleBodyView<LiftedTag> condition, const RuleHeads& heads, ygg::float_t cost)
    {
        if (!condition.get_numeric_constraints().empty())
            return {};

        // Copies, since emitting rules inserts into the repository that holds the condition.
        auto variables = urd::flat_vector<urd::index<formalism::Variable>> {};
        for (const auto variable : condition.get_variables())
            variables.push_back(variable.index());
        auto parameters = formalism::checkout<formalism::Parameters>(m_context->builder());
        for (const auto variable : variables)
            urd::append(parameters->variables, m_context->destination().view(variable));
        m_parameters = m_context->destination().insert(*parameters, m_context->builder()).first.index();
        auto body = Body {};
        for (const auto literal : condition.get_literals<formalism::StaticTag>())
            body.static_literals.push_back(literal.index());
        for (const auto literal : condition.get_literals<formalism::FluentTag>())
            body.fluent_literals.push_back(literal.index());
        for (const auto literal : condition.get_literals<formalism::DerivedTag>())
            body.derived_literals.push_back(literal.index());
        // Projections are shared within a rule only: the main rules of different rules must differ.
        m_projection_keys.clear();
        m_projections.clear();

        auto groups = std::vector<std::pair<Parameters, RuleHeads>> {};
        auto head_parameters = Parameters {};
        boost::mp11::mp_for_each<MutableTags>(
            [&]<typename F>(F)
            {
                for (const auto head : heads.template get<F>())
                {
                    const auto parameters = formalism::collect_parameters(urd::resolve(head, m_context->destination()));
                    for (const auto p : parameters)
                        head_parameters.insert(p);
                    auto group = std::ranges::find_if(groups,
                                                      [&](const auto& g)
                                                      { return g.first.size() == parameters.size() && std::ranges::all_of(parameters, [&](const auto p) { return g.first.contains(p); }); });
                    if (group == groups.end())
                        group = groups.insert(groups.end(), { parameters, RuleHeads {} });
                    group->second.template get<F>().push_back(head);
                }
            });
        // A variable that no precondition uses is bound only by the heads that use it, so the groups could not recover the
        // binding of an action.
        const auto per_head = m_head_groups && groups.size() > 1 && parameters_of(body).size() == variables.size();
        if (!per_head)
        {
            groups.clear();
            groups.emplace_back(std::move(head_parameters), heads);
        }

        // The main rule of each group, widest first, so that a group joins a main rule that keeps all its variables.
        auto mains = std::vector<std::tuple<Body, RuleHeads, Parameters>> {};
        for (auto& [group_parameters, group_heads] : groups)
        {
            auto main_body = project(body, group_parameters, variables);
            auto kept = parameters_of(main_body);
            mains.emplace_back(std::move(main_body), std::move(group_heads), std::move(kept));
        }
        std::ranges::stable_sort(mains, std::greater {}, [](const auto& m) { return std::get<2>(m).size(); });
        auto kept_mains = std::vector<std::tuple<Body, RuleHeads, Parameters>> {};
        for (auto& [main_body, main_heads, kept] : mains)
        {
            const auto wider = std::ranges::find_if(kept_mains,
                                                    [&](const auto& m)
                                                    { return std::ranges::all_of(kept, [&](const auto p) { return std::get<2>(m).contains(p); }); });
            if (wider == kept_mains.end())
            {
                kept_mains.emplace_back(std::move(main_body), std::move(main_heads), std::move(kept));
                continue;
            }
            boost::mp11::mp_for_each<MutableTags>(
                [&]<typename F>(F)
                {
                    for (const auto head : main_heads.template get<F>())
                        std::get<1>(*wider).template get<F>().push_back(head);
                });
        }
        if (kept_mains.size() == 1 && std::get<2>(kept_mains.front()).size() == variables.size())
            return {};  // Nothing projected.

        auto result = urd::flat_vector<RuleSplitting::Rule> {};
        for (const auto& [main_body, main_heads, kept] : kept_mains)
        {
            emit_projections(main_body, variables);
            const auto [main_rule, positions] = emit_rule(variables, main_body, main_heads, cost);
            m_splitting->origins.emplace(main_rule, RuleSplitting::Origin { variables.size(), positions });
            result.push_back(main_rule);
        }
        if (result.size() > 1)
        {
            auto positions = urd::Store<urd::sequence<ygg::uint_t>> {};
            for (const auto parameter : head_parameters)
                positions.push_back(parameter.value);
            std::ranges::sort(positions);
            for (const auto rule : result)
                m_splitting->head_group_rules.emplace(rule, positions);
        }
        return result;
    }

private:
    using Parameters = urd::Store<urd::set<formalism::ParameterIndex>>;
    using Substitution = formalism::unification::SubstitutionFunction<formalism::Term>;

    struct Body
    {
        urd::Store<urd::sequence<StaticLiteral>> static_literals;
        urd::Store<urd::sequence<FluentLiteral>> fluent_literals;
        urd::Store<urd::sequence<DerivedLiteral>> derived_literals;

        /// Whether the body has no literal over facts that evaluation derives.
        [[nodiscard]] bool has_no_mutable_literals() const noexcept { return fluent_literals.empty() && derived_literals.empty(); }

        [[nodiscard]] bool empty() const noexcept { return static_literals.empty() && has_no_mutable_literals(); }
    };

    struct Projection
    {
        Body projected;
        Body rest;
        urd::Store<urd::sequence<formalism::ParameterIndex>> kept;
    };

    /// At most this many variables are kept by a projection: wider projections can derive far more atoms than they save.
    static constexpr size_t max_kept_variables = 2;

    /// The literals of a body, each kind sorted: bodies with the same key are the same conjunction.
    [[nodiscard]] static std::vector<ygg::uint_t> key_of(const Body& body)
    {
        auto key = std::vector<ygg::uint_t> {};
        const auto append = [&](const auto& literals)
        {
            const auto begin = key.size();
            for (const auto literal : literals)
                key.push_back(static_cast<ygg::uint_t>(literal.value));
            std::sort(key.begin() + static_cast<std::ptrdiff_t>(begin), key.end());
            key.push_back(std::numeric_limits<ygg::uint_t>::max());
        };
        append(body.static_literals);
        append(body.fluent_literals);
        append(body.derived_literals);
        return key;
    }

    /// The body with the variables that no head parameter needs projected away, one projection at a time.
    Body project(Body body, const Parameters& head_parameters, const urd::flat_vector<urd::index<formalism::Variable>>& variables)
    {
        while (auto projection = choose_projection(body, head_parameters, variables.size()))
        {
            restrict_kept_variables(projection->rest, projection->kept, projection->projected);
            projection->rest.derived_literals.push_back(get_or_create_projection(std::move(projection->projected), projection->kept));
            body = std::move(projection->rest);
        }
        return body;
    }

    /// The literal of the projection of the given preconditions onto the kept variables. Its rule is emitted only once a main
    /// rule uses it (emit_projections): a group that joins a wider one leaves its projections unused.
    DerivedLiteral get_or_create_projection(Body projected, const urd::Store<urd::sequence<formalism::ParameterIndex>>& kept)
    {
        auto key = key_of(projected);
        for (const auto p : kept)
            key.push_back(p.value);
        if (const auto it = m_projection_keys.find(key); it != m_projection_keys.end())
            return m_projections[it->second].literal;

        const auto literal = create_projection_atom(kept);
        m_projection_keys.emplace(std::move(key), m_projections.size());
        m_projections.push_back(PendingProjection { std::move(projected), literal, false });
        return literal;
    }

    /// Emits the rules of the projections that the body uses, and of those that they use in turn.
    void emit_projections(const Body& body, const urd::flat_vector<urd::index<formalism::Variable>>& variables)
    {
        for (const auto literal : body.derived_literals)
        {
            const auto it = std::ranges::find_if(m_projections, [&](const auto& p) { return p.literal == literal; });
            if (it == m_projections.end() || it->emitted)
                continue;
            it->emitted = true;
            emit_projections(it->projected, variables);
            const auto atom = urd::resolve(literal, m_context->destination()).get_atom();
            auto projection_heads = RuleHeads {};
            projection_heads.template get<formalism::DerivedTag>().push_back(atom.index());
            const auto [projection_rule, positions] = emit_rule(variables, it->projected, projection_heads, static_cast<ygg::float_t>(0));
            urd::append(m_program->rules, m_context->destination().view(projection_rule));
            m_splitting->origins.emplace(projection_rule, RuleSplitting::Origin { variables.size(), positions });
            m_splitting->projection_rules.emplace(atom.get_predicate().index(), projection_rule);
        }
    }

    template<formalism::FactKind F>
    [[nodiscard]] Parameters parameters_of(urd::index<formalism::Literal<LiftedTag, F>> literal) const
    { return formalism::collect_parameters(urd::resolve(literal, m_context->destination())); }

    [[nodiscard]] Parameters parameters_of(const Body& body) const
    {
        auto result = Parameters {};
        for (const auto literal : body.static_literals)
            formalism::collect_parameters(urd::resolve(literal, m_context->destination()), result);
        for (const auto literal : body.fluent_literals)
            formalism::collect_parameters(urd::resolve(literal, m_context->destination()), result);
        for (const auto literal : body.derived_literals)
            formalism::collect_parameters(urd::resolve(literal, m_context->destination()), result);
        return result;
    }

    /// The projection of a single variable, with the static literals whose variables it covers, that keeps the fewest variables.
    /// A projection must leave a precondition with a variable outside it, which it then joins with: otherwise the projection
    /// rule enumerates the same bindings as the rule did.
    [[nodiscard]] std::optional<Projection> choose_projection(const Body& body, const Parameters& head_parameters, size_t num_variables) const
    {
        auto best = std::optional<Projection> {};
        for (ygg::uint_t position = 0; position < num_variables; ++position)
        {
            const auto variable = formalism::ParameterIndex(position);
            if (head_parameters.contains(variable))
                continue;

            auto candidate = Projection {};
            const auto partition = [&](const auto& literals, auto& projected, auto& rest)
            {
                for (const auto literal : literals)
                    (parameters_of(literal).contains(variable) ? projected : rest).push_back(literal);
            };
            partition(body.static_literals, candidate.projected.static_literals, candidate.rest.static_literals);
            partition(body.fluent_literals, candidate.projected.fluent_literals, candidate.rest.fluent_literals);
            partition(body.derived_literals, candidate.projected.derived_literals, candidate.rest.derived_literals);
            // A projection of static literals alone would derive the same atoms in every evaluation.
            if (candidate.projected.has_no_mutable_literals() || candidate.rest.empty())
                continue;

            const auto covered = parameters_of(candidate.projected);
            erase_if(candidate.rest.static_literals,
                     [&](const auto literal)
                     {
                         const auto parameters = parameters_of(literal);
                         const auto inside = !parameters.empty() && std::ranges::all_of(parameters, [&](auto p) { return covered.contains(p); });
                         if (inside)
                             candidate.projected.static_literals.push_back(literal);
                         return inside;
                     });

            if (candidate.rest.empty())
                continue;
            const auto rest_parameters = parameters_of(candidate.rest);
            if (std::ranges::all_of(rest_parameters, [&](auto p) { return covered.contains(p); }))
                continue;

            for (const auto p : covered)
                if (head_parameters.contains(p) || rest_parameters.contains(p))
                    candidate.kept.push_back(p);
            std::ranges::sort(candidate.kept);
            if (candidate.kept.size() > max_kept_variables)
                continue;

            if (!best || candidate.kept.size() < best->kept.size())
                best = std::move(candidate);
        }
        return best;
    }

    /// Restricts each kept variable of a projection by the static literals of the rest of the rule: the objects that such a
    /// literal admits at the variable form a static unary predicate, which the projection rule gets in addition. The rest keeps
    /// its literals, so this only adds constraints that every binding of the rule satisfies.
    void restrict_kept_variables(const Body& rest, const urd::Store<urd::sequence<formalism::ParameterIndex>>& kept, Body& projected)
    {
        for (const auto variable : kept)
            for (const auto literal : rest.static_literals)
                if (const auto parameters = parameters_of(literal);
                    urd::resolve(literal, m_context->destination()).get_polarity() && parameters.contains(variable) && parameters.size() > 1)
                    projected.static_literals.push_back(get_or_create_domain_literal(literal, variable));
    }

    /// A literal over the variable alone that admits the objects that the static literal admits at the variable.
    StaticLiteral get_or_create_domain_literal(StaticLiteral literal, formalism::ParameterIndex variable)
    {
        const auto atom = urd::resolve(literal, m_context->destination()).get_atom();
        const auto key = std::pair(atom.index(), variable);
        if (const auto it = m_domain_literals.find(key); it != m_domain_literals.end())
            return it->second;

        auto predicate = formalism::checkout<formalism::Predicate<formalism::StaticTag>>(m_context->builder());
        predicate->name = "__tyr_domain_" + std::to_string(m_domain_literals.size());
        predicate->arity = 1;
        const auto new_predicate = m_context->destination().insert(*predicate, m_context->builder()).first.index();
        urd::append(m_program->static_predicates, m_context->destination().view(new_predicate));

        auto pattern = urd::Store<urd::sequence<formalism::Term>> {};
        for (const auto term : atom.get_terms())
            urd::append(pattern, term);
        const auto atom_parameters = formalism::collect_parameters(atom);
        const auto sigma = Substitution(urd::Store<urd::sequence<formalism::ParameterIndex>>(atom_parameters.begin(), atom_parameters.end()));

        auto objects = urd::Store<urd::set<urd::index<formalism::Object>>> {};
        for (const auto binding : rows(*m_static_facts, atom.get_predicate().index().value))
        {
            auto element = urd::Store<urd::sequence<formalism::Term>> {};
            for (const auto object : binding.template get<urd::index<formalism::Object>>())
                element.emplace_back(object);
            if (const auto match = formalism::unification::match(pattern, element, sigma))
            {
                const auto& value = (*match)[variable];
                URD_ASSUME(value.has_value());  ///< The variable occurs in the matched atom.
                const auto object = formalism::unification::get_object(*value);
                if (objects.insert(object).second)
                {
                    auto domain_binding = formalism::checkout<ygg::Row<formalism::Predicate<formalism::StaticTag>>>(m_context->builder());
                    urd::store(domain_binding->relation, m_context->destination().view(new_predicate));
                    domain_binding->values.push_back(object.value);
                    auto ground_atom = formalism::checkout<formalism::Atom<GroundTag, formalism::StaticTag>>(m_context->builder());
                    urd::store(ground_atom->row, m_context->destination().insert(*domain_binding, m_context->builder()).first);
                    urd::append(m_program->static_atoms, m_context->destination().insert(*ground_atom, m_context->builder()).first);
                }
            }
        }

        const auto result = create_literal<formalism::StaticTag>(new_predicate, { variable });
        m_domain_literals.emplace(key, result);
        return result;
    }

    /// A literal over a new derived predicate, the projection's, of the kept variables.
    DerivedLiteral create_projection_atom(const urd::Store<urd::sequence<formalism::ParameterIndex>>& kept)
    {
        auto predicate = formalism::checkout<formalism::Predicate<formalism::DerivedTag>>(m_context->builder());
        predicate->name = "__tyr_projection_" + std::to_string(m_num_projections++);
        predicate->arity = kept.size();
        const auto new_predicate = m_context->destination().insert(*predicate, m_context->builder()).first.index();
        urd::append(m_program->derived_predicates, m_context->destination().view(new_predicate));
        return create_literal<formalism::DerivedTag>(new_predicate, kept);
    }

    template<formalism::FactKind F>
    urd::index<formalism::Literal<LiftedTag, F>> create_literal(urd::index<formalism::Predicate<F>> predicate,
                                                                const urd::Store<urd::sequence<formalism::ParameterIndex>>& parameters)
    {
        auto atom = formalism::checkout<formalism::Atom<LiftedTag, F>>(m_context->builder());
        const auto& destination = m_context->destination();
        urd::store(atom->parameters, destination.view(m_parameters));
        urd::store(atom->predicate, destination.view(predicate));
        for (const auto parameter : parameters)
            urd::build_member(atom->terms.emplace_back(), formalism::Term(parameter), destination);
        auto literal = formalism::checkout<formalism::Literal<LiftedTag, F>>(m_context->builder());
        urd::store(literal->atom, m_context->destination().insert(*atom, m_context->builder()).first);
        literal->polarity = true;
        return m_context->destination().insert(*literal, m_context->builder()).first.index();
    }

    /// The atom with each parameter renumbered to its position among the emitted rule's variables, its `parameters`.
    template<formalism::FactKind F>
    urd::index<formalism::Atom<LiftedTag, F>> renumber(formalism::AtomView<LiftedTag, F> atom,
                                                       const urd::Store<urd::map<formalism::ParameterIndex, formalism::ParameterIndex>>& local,
                                                       urd::index<formalism::Parameters> parameters)
    {
        auto data = formalism::checkout<formalism::Atom<LiftedTag, F>>(m_context->builder());
        const auto& destination = m_context->destination();
        urd::store(data->parameters, destination.view(parameters));
        urd::store(data->predicate, atom.get_predicate());
        for (const auto term : atom.get_terms())
        {
            const auto value = urd::as_member<formalism::Term>(term);
            urd::build_member(data->terms.emplace_back(),
                              formalism::unification::is_parameter(value) ? formalism::Term(local.at(formalism::unification::get_parameter(value))) : value,
                              destination);
        }
        return m_context->destination().insert(*data, m_context->builder()).first.index();
    }

    template<formalism::FactKind F>
    urd::index<formalism::Literal<LiftedTag, F>> renumber(urd::index<formalism::Literal<LiftedTag, F>> literal,
                                                          const urd::Store<urd::map<formalism::ParameterIndex, formalism::ParameterIndex>>& local,
                                                          urd::index<formalism::Parameters> parameters)
    {
        const auto view = urd::resolve(literal, m_context->destination());
        auto data = formalism::checkout<formalism::Literal<LiftedTag, F>>(m_context->builder());
        urd::store(data->atom, m_context->destination().view(renumber(view.get_atom(), local, parameters)));
        data->polarity = view.get_polarity();
        return m_context->destination().insert(*data, m_context->builder()).first.index();
    }

    /// The rule over the variables that its body uses, in action rule order, and the action rule position of each of them.
    std::pair<urd::index<formalism::Rule<LiftedTag>>, urd::Store<urd::sequence<ygg::uint_t>>>
    emit_rule(const urd::flat_vector<urd::index<formalism::Variable>>& variables, const Body& body, const RuleHeads& heads, ygg::float_t cost)
    {
        auto positions = urd::Store<urd::sequence<ygg::uint_t>> {};
        for (const auto parameter : parameters_of(body))
            positions.push_back(parameter.value);
        std::ranges::sort(positions);
        auto local = urd::Store<urd::map<formalism::ParameterIndex, formalism::ParameterIndex>> {};
        for (size_t i = 0; i < positions.size(); ++i)
            local.emplace(formalism::ParameterIndex(positions[i]), formalism::ParameterIndex(static_cast<ygg::uint_t>(i)));

        auto condition = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(m_context->builder());
        for (const auto position : positions)
            urd::append(condition->variables, m_context->destination().view(variables[position]));
        auto parameters = formalism::checkout<formalism::Parameters>(m_context->builder());
        urd::build_member(parameters->variables, condition->variables, m_context->destination());
        const auto rule_parameters = m_context->destination().insert(*parameters, m_context->builder()).first.index();
        for (const auto literal : body.static_literals)
            urd::append(condition->static_literals, m_context->destination().view(renumber(literal, local, rule_parameters)));
        for (const auto literal : body.fluent_literals)
            urd::append(condition->fluent_literals, m_context->destination().view(renumber(literal, local, rule_parameters)));
        for (const auto literal : body.derived_literals)
            urd::append(condition->derived_literals, m_context->destination().view(renumber(literal, local, rule_parameters)));
        const auto new_condition = m_context->destination().insert(*condition, m_context->builder()).first;

        auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(m_context->builder());
        for (const auto variable : new_condition.get_variables())
            urd::append(rule->variables, variable);
        urd::store(rule->body, new_condition);
        for (const auto head : heads.template get<formalism::FluentTag>())
            urd::append(rule->fluent_heads, m_context->destination().view(renumber(urd::resolve(head, m_context->destination()), local, rule_parameters)));
        for (const auto head : heads.template get<formalism::DerivedTag>())
            urd::append(rule->derived_heads, m_context->destination().view(renumber(urd::resolve(head, m_context->destination()), local, rule_parameters)));
        rule->cost = cost;
        return { m_context->destination().insert(*rule, m_context->builder()).first.index(), std::move(positions) };
    }

    urd::builder<formalism::Program<LiftedTag>, formalism::Repository>* m_program;
    RuleSplitting* m_splitting;
    formalism::GroundingContext<formalism::Builder, formalism::Repository>* m_context;
    const TaggedFactSets<formalism::StaticTag>* m_static_facts;
    bool m_head_groups;
    size_t m_num_projections = 0;
    struct PendingProjection
    {
        Body projected;
        DerivedLiteral literal;
        bool emitted;
    };
    /// The projections of the rule being split, and their positions by their preconditions and kept variables. A projection
    /// that no emitted rule uses keeps its predicate, which derives nothing.
    std::map<std::vector<ygg::uint_t>, size_t> m_projection_keys;
    std::vector<PendingProjection> m_projections;
    /// The variables of the rule being split: the parameters of the atoms built for it before they are renumbered.
    urd::index<formalism::Parameters> m_parameters;
    urd::Store<urd::map<std::pair<urd::index<formalism::Atom<LiftedTag, formalism::StaticTag>>, formalism::ParameterIndex>, StaticLiteral>> m_domain_literals;
};

}

formalism::ProgramView<LiftedTag> split_rules(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository, RuleSplitting& splitting, bool head_groups)
{
    auto builder = formalism::Builder {};
    auto context = formalism::GroundingContext { builder, repository };
    auto result = formalism::checkout<formalism::Program<LiftedTag>>(builder);
    formalism::list_except_rules(program, *result);
    // The static predicates come first in the repository, as the fact sets require.
    // The program's own static predicates and atoms: the result's, copied within this repository.
    auto static_facts = TaggedFactSets<formalism::StaticTag>(program.template get_predicates<formalism::StaticTag>(), repository);
    for (const auto atom : program.template get_atoms<formalism::StaticTag>())
        insert(static_facts, atom.get_row().index());
    auto splitter = Splitter(*result, splitting, context, static_facts, head_groups);
    // Only rules of the program are inserted: rule workspaces are indexed by rule.
    for (const auto rule : program.get_rules())
    {
        auto heads = Splitter::RuleHeads {};
        boost::mp11::mp_for_each<MutableTags>(
            [&]<typename F>(F)
            {
                for (const auto head : rule.template get_heads<F>())
                    heads.template get<F>().push_back(head.index());
            });
        if (const auto main_rules = splitter.split(rule.get_body(), heads, rule.get_cost()); !main_rules.empty())
        {
            for (const auto main_rule : main_rules)
                urd::append(result->rules, repository.view(main_rule));
            splitting.rules.emplace(rule.index(), main_rules.front());
            auto& all = splitting.main_rules[rule.index()];
            for (const auto main_rule : main_rules)
                all.push_back(main_rule);
        }
        else
        {
            // The rule as it is: the output's layer stands on the source's.
            urd::append(result->rules, rule);
            splitting.rules.emplace(rule.index(), rule.index());
        }
    }

    return repository.insert(*result, builder).first;
}

}
