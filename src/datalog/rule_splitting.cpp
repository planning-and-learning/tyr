// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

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
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/unification/match.hpp"
#include "tyr/formalism/unification/term_operations.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <boost/mp11.hpp>
#include <concepts>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <string>
#include <type_traits>
#include <urd/config.hpp>
#include <urd/elements/clone.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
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
    using StaticLiteral = urd::data<formalism::Literal<LiftedTag, formalism::StaticTag>>;
    using FluentLiteral = urd::data<formalism::Literal<LiftedTag, formalism::FluentTag>>;
    using DerivedLiteral = urd::data<formalism::Literal<LiftedTag, formalism::DerivedTag>>;
    /// The heads of kind F of a rule.
    template<typename F>
    using Heads = urd::Store<urd::sequence<urd::index<formalism::Atom<LiftedTag, F>>>>;
    using RuleHeads = MutableFamily<Heads>;

    Splitter(urd::builder<formalism::Program<LiftedTag>, formalism::Repository>& program,
             RuleSplitting& splitting,
             formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
             const TaggedFactSets<formalism::StaticTag>& static_facts) :
        m_program(&program),
        m_splitting(&splitting),
        m_context(&context),
        m_static_facts(&static_facts)
    {
    }

    /// The main rules of the rule with the given heads, or none if nothing can be projected: one for all heads, or, where
    /// that lowers the estimated number of bindings, one for each group of heads that use the same variables (unless another
    /// group's rule keeps all of its variables). The projection rules that they use are added to the program.
    urd::Store<urd::sequence<RuleSplitting::Rule>> split(formalism::RuleView<LiftedTag> rule, const RuleHeads& heads)
    {
        const auto condition = rule.body();
        if (!condition.numeric_constraints().empty())
            return {};
        // ponytail: a cost term over the rule's variables keeps the rule whole; renumber the terms to split it too.
        auto cost_parameters = Parameters {};
        for (const auto term : rule.cost().terms())
            formalism::collect_parameters(term, cost_parameters);
        if (!cost_parameters.empty())
            return {};

        // Copies, since emitting rules inserts into the repository that holds the condition.
        auto variables = urd::Store<urd::sequence<urd::index<formalism::Variable>>, urd::flat> {};
        for (const auto variable : condition.variables())
            variables.push_back(variable.index());
        auto parameters = formalism::checkout<formalism::Parameters>(m_context->builder());
        for (const auto variable : variables)
            urd::append(parameters->variables, m_context->destination().view(variable));
        m_parameters = m_context->destination().insert(*parameters, m_context->builder()).first.index();
        auto body = Body {};
        for (const auto literal : condition.literals<formalism::StaticTag>())
            body.static_literals.push_back(urd::record(literal));
        for (const auto literal : condition.literals<formalism::FluentTag>())
            body.fluent_literals.push_back(urd::record(literal));
        for (const auto literal : condition.literals<formalism::DerivedTag>())
            body.derived_literals.push_back(urd::record(literal));

        count_objects(body, variables.size());
        m_projections.clear();
        auto mains = project_groups(group_heads(heads, body, false), body, variables.size());
        // Only the heads that use a variable without a precondition bind it, so they stay together.
        if (parameters_of(body).size() == variables.size())
            if (auto split = project_groups(group_heads(heads, body, true), body, variables.size());
                split.size() > 1 && num_bindings(split) < num_bindings(mains))
                mains = std::move(split);

        for (auto& main : mains)
            emit_projections(main.body, variables);
        if (std::ranges::none_of(m_projections, [](const auto& projection) { return projection.literal.has_value(); }))
            return {};

        auto result = urd::Store<urd::sequence<RuleSplitting::Rule>> {};
        for (const auto& main : mains)
            result.push_back(emit_split_rule(variables, main.body, main.heads, rule.cost()));
        return result;
    }

private:
    using Parameters = urd::Store<urd::set<formalism::ParameterPosition>>;
    using Substitution = formalism::unification::SubstitutionFunction<formalism::Term>;

    struct Body
    {
        urd::Store<urd::sequence<StaticLiteral>> static_literals;
        urd::Store<urd::sequence<FluentLiteral>> fluent_literals;
        urd::Store<urd::sequence<DerivedLiteral>> derived_literals;
        /// The projections it joins with (positions in m_projections), whose literals emit_projections adds.
        urd::Store<urd::sequence<ygg::uint_t>> projections;

        /// Whether the body has no literal over facts that evaluation derives.
        [[nodiscard]] bool has_no_mutable_literals() const noexcept { return fluent_literals.empty() && derived_literals.empty() && projections.empty(); }

        [[nodiscard]] bool empty() const noexcept { return static_literals.empty() && has_no_mutable_literals(); }

        friend bool operator==(const Body&, const Body&) = default;
    };

    /// The heads of a rule that use the same variables, and these variables.
    struct HeadGroup
    {
        Parameters parameters;
        RuleHeads heads;
    };

    /// A main rule before it is emitted, and the variables its body keeps.
    struct MainRule
    {
        Body body;
        RuleHeads heads;
        Parameters kept;
    };

    /// Preconditions projected onto the kept variables; its rule exists, and derives `literal`, once an emitted rule uses it.
    struct SharedProjection
    {
        Body projected;
        urd::Store<urd::sequence<formalism::ParameterPosition>> kept;
        std::optional<DerivedLiteral> literal;
    };

    struct Projection
    {
        Body projected;
        Body rest;
        urd::Store<urd::sequence<formalism::ParameterPosition>> kept;
    };

    /// At most this many variables are kept by a projection: wider projections can derive far more atoms than they save.
    static constexpr size_t max_kept_variables = 2;

    template<formalism::FactKind F>
    [[nodiscard]] Parameters parameters_of(const urd::data<formalism::Literal<LiftedTag, F>>& literal) const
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
        for (const auto projection : body.projections)
            result.insert(m_projections[projection].kept.begin(), m_projections[projection].kept.end());
        return result;
    }

    [[nodiscard]] static bool contains_all(const Parameters& parameters, const Parameters& others)
    { return std::ranges::all_of(others, [&](const auto p) { return parameters.contains(p); }); }

    /// The heads in one group, or, if `separate`, grouped by their variables, without those that are preconditions: they
    /// derive nothing.
    [[nodiscard]] urd::Store<urd::sequence<HeadGroup>> group_heads(const RuleHeads& heads, const Body& body, bool separate) const
    {
        auto groups = urd::Store<urd::sequence<HeadGroup>> {};
        boost::mp11::mp_for_each<MutableTags>(
            [&]<typename F>(F)
            {
                const auto& preconditions = [&]() -> const auto&
                {
                    if constexpr (std::same_as<F, formalism::FluentTag>)
                        return body.fluent_literals;
                    else
                        return body.derived_literals;
                }();
                for (const auto head : heads.template get<F>())
                {
                    if (separate && std::ranges::any_of(preconditions, [&](const auto& literal) { return literal.polarity && literal.atom == head; }))
                        continue;
                    const auto parameters = formalism::collect_parameters(urd::resolve(head, m_context->destination()));
                    auto group = std::ranges::find_if(groups,
                                                      [&](const auto& other)
                                                      {
                                                          return !separate
                                                                 || (contains_all(other.parameters, parameters) && contains_all(parameters, other.parameters));
                                                      });
                    if (group == groups.end())
                    {
                        groups.push_back(HeadGroup {});
                        group = std::prev(groups.end());
                    }
                    group->parameters.insert(parameters.begin(), parameters.end());
                    group->heads.template get<F>().push_back(head);
                }
            });
        return groups;
    }

    /// The main rule of each group of heads.
    [[nodiscard]] urd::Store<urd::sequence<MainRule>> project_groups(urd::Store<urd::sequence<HeadGroup>> groups, const Body& body, size_t num_variables)
    {
        auto mains = urd::Store<urd::sequence<MainRule>> {};
        for (auto& [parameters, heads] : groups)
        {
            auto main_body = project(body, parameters, num_variables);
            auto kept = parameters_of(main_body);
            mains.push_back(MainRule { std::move(main_body), std::move(heads), std::move(kept) });
        }
        join_narrower(mains);
        return mains;
    }

    /// Sets m_num_objects for the rule with the given body.
    void count_objects(const Body& body, size_t num_variables)
    {
        m_num_objects.assign(num_variables, static_cast<double>(m_context->destination().template size<formalism::Object>()));
        for (const auto& literal : body.static_literals)
            if (literal.polarity)
                for (const auto variable : parameters_of(literal))
                    m_num_objects[variable.value] = std::min(m_num_objects[variable.value], num_objects(literal, variable, {}));
    }

    /// The estimated number of bindings of the main rules and of the projections that they use, where every derived fact holds.
    [[nodiscard]] double num_bindings(const urd::Store<urd::sequence<MainRule>>& mains) const
    {
        auto used = urd::Store<urd::set<ygg::uint_t>> {};
        auto result = 0.0;
        const auto add = [&](const auto& self, const Body& body) -> void
        {
            result += num_bindings(body);
            for (const auto position : body.projections)
                if (used.insert(position).second)
                    self(self, m_projections[position].projected);
        };
        for (const auto& main : mains)
            add(add, main.body);
        return result;
    }

    /// The estimated number of bindings of a body where every fact that evaluation derives holds: binds the variables one by
    /// one, always the one to which the static literals leave the fewest objects on average.
    [[nodiscard]] double num_bindings(const Body& body) const
    {
        auto open = parameters_of(body);
        auto bound = Parameters {};
        auto num_objects_left = m_num_objects;
        auto result = 1.0;
        while (!open.empty())
        {
            const auto next = *std::ranges::min_element(open, {}, [&](auto variable) { return std::pair(num_objects_left[variable.value], variable); });
            result *= num_objects_left[next.value];
            bound.insert(next);
            open.erase(next);
            // Only the literals of the bound variable can now leave fewer objects.
            for (const auto& literal : body.static_literals)
            {
                if (!literal.polarity || is_domain_literal(literal))
                    continue;
                const auto parameters = parameters_of(literal);
                if (!parameters.contains(next))
                    continue;
                for (const auto variable : parameters)
                    if (open.contains(variable))
                        num_objects_left[variable.value] = std::min(num_objects_left[variable.value], num_objects(literal, variable, bound));
            }
        }
        return result;
    }

    /// Whether domain_literal created the literal: the static facts have no predicate for it.
    [[nodiscard]] bool is_domain_literal(const StaticLiteral& literal) const
    { return urd::resolve(literal, m_context->destination()).atom().predicate().index().value >= m_static_facts->predicate.size(); }

    /// The number of objects that the static literal admits at the variable, on average over the bindings of its bound ones.
    [[nodiscard]] double num_objects(const StaticLiteral& literal, formalism::ParameterPosition variable, const Parameters& bound) const
    {
        const auto atom = urd::resolve(literal, m_context->destination()).atom();
        const auto pattern = pattern_of(atom);
        auto keys = urd::Store<urd::set<std::vector<ygg::uint_t>>> {};
        auto extended = urd::Store<urd::set<std::vector<ygg::uint_t>>> {};
        for (const auto binding : rows(*m_static_facts, atom.predicate()))
        {
            auto key = std::vector<ygg::uint_t> {};
            auto value = ygg::uint_t { 0 };
            auto matches = true;
            size_t position = 0;
            for (const auto object : binding.template get<urd::index<formalism::Object>>())
            {
                const auto& term = pattern[position++];
                if (!formalism::unification::is_parameter(term))
                    matches &= formalism::unification::object(term) == object;
                else if (formalism::unification::parameter(term) == variable)
                    value = object.value;
                else if (bound.contains(formalism::unification::parameter(term)))
                    key.push_back(object.value);
            }
            if (!matches)
                continue;
            keys.insert(key);
            key.push_back(value);
            extended.insert(std::move(key));
        }
        return keys.empty() ? 0.0 : static_cast<double>(extended.size()) / static_cast<double>(keys.size());
    }

    /// Moves the heads of each main rule whose variables another one keeps to that one, where they derive the same atoms.
    static void join_narrower(urd::Store<urd::sequence<MainRule>>& mains)
    {
        std::ranges::stable_sort(mains, std::ranges::greater {}, [](const auto& main) { return main.kept.size(); });
        auto result = urd::Store<urd::sequence<MainRule>> {};
        for (auto& main : mains)
        {
            const auto wider = std::ranges::find_if(result, [&](const auto& other) { return contains_all(other.kept, main.kept); });
            if (wider == result.end())
            {
                result.push_back(std::move(main));
                continue;
            }
            boost::mp11::mp_for_each<MutableTags>(
                [&]<typename F>(F)
                {
                    for (const auto head : main.heads.template get<F>())
                        wider->heads.template get<F>().push_back(head);
                });
        }
        mains = std::move(result);
    }

    /// The body with variables that the heads do not use projected away, one projection at a time: as many as give the lowest
    /// estimated number of bindings, since a projection rule can have more bindings than it saves.
    [[nodiscard]] Body project(Body body, const Parameters& head_parameters, size_t num_variables)
    {
        auto best = body;
        auto lowest = num_bindings(body);
        auto num_projection_bindings = 0.0;
        while (auto projection = choose_projection(body, head_parameters, num_variables))
        {
            restrict_kept_variables(projection->rest, projection->kept, projection->projected);
            num_projection_bindings += num_bindings(projection->projected);
            body = std::move(projection->rest);
            body.projections.push_back(share_projection(std::move(projection->projected), std::move(projection->kept)));
            if (const auto total = num_projection_bindings + num_bindings(body); total < lowest)
            {
                best = body;
                lowest = total;
            }
        }
        return best;
    }

    /// The position of the projection in m_projections, where the main rules of one source rule share it.
    ygg::uint_t share_projection(Body projected, urd::Store<urd::sequence<formalism::ParameterPosition>> kept)
    {
        const auto it = std::ranges::find_if(m_projections, [&](const auto& other) { return other.projected == projected && other.kept == kept; });
        const auto position = static_cast<ygg::uint_t>(std::distance(m_projections.begin(), it));
        if (it == m_projections.end())
            m_projections.push_back(SharedProjection { std::move(projected), std::move(kept), std::nullopt });
        return position;
    }

    /// Adds the literals of the body's projections to it, and the rules of those that have none yet to the program.
    void emit_projections(Body& body, const urd::Store<urd::sequence<urd::index<formalism::Variable>>, urd::flat>& variables)
    {
        for (const auto position : body.projections)
        {
            auto& projection = m_projections[position];
            if (!projection.literal)
            {
                emit_projections(projection.projected, variables);
                projection.literal = create_projection_atom(projection.kept);
                const auto atom = urd::resolve(*projection.literal, m_context->destination()).atom();
                auto heads = RuleHeads {};
                heads.template get<formalism::DerivedTag>().push_back(atom.index());
                // A projection rule costs nothing.
                auto no_cost = formalism::checkout<formalism::RuleCost<LiftedTag>>(m_context->builder());
                const auto rule =
                    emit_split_rule(variables, projection.projected, heads, m_context->destination().insert(*no_cost, m_context->builder()).first);
                urd::append(m_program->rules, m_context->destination().view(rule));
                m_splitting->projection_rules.emplace(atom.predicate().index(), rule);
            }
            body.derived_literals.push_back(*projection.literal);
        }
        body.projections.clear();
    }

    /// Emits a rule that replaces part of the source rule, and records its origin.
    RuleSplitting::Rule emit_split_rule(const urd::Store<urd::sequence<urd::index<formalism::Variable>>, urd::flat>& variables,
                                        const Body& body,
                                        const RuleHeads& heads,
                                        formalism::RuleCostView<LiftedTag> cost)
    {
        const auto [rule, positions] = emit_rule(variables, body, heads, cost);
        m_splitting->origins.emplace(rule, RuleSplitting::Origin { variables.size(), positions });
        return rule;
    }

    /// The projection of a single variable, with the static literals whose variables it covers, that keeps the fewest variables.
    /// A projection must leave a precondition with a variable outside it, which it then joins with: otherwise the projection
    /// rule enumerates the same bindings as the rule did.
    [[nodiscard]] std::optional<Projection> choose_projection(const Body& body, const Parameters& head_parameters, size_t num_variables) const
    {
        auto best = std::optional<Projection> {};
        for (ygg::uint_t position = 0; position < num_variables; ++position)
        {
            const auto variable = formalism::ParameterPosition(position);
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
            for (const auto projection : body.projections)
                (std::ranges::find(m_projections[projection].kept, variable) != m_projections[projection].kept.end() ? candidate.projected : candidate.rest)
                    .projections.push_back(projection);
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
            // Both sides keep what restricts a kept variable alone.
            for (const auto literal : candidate.projected.static_literals)
                if (const auto parameters = parameters_of(literal);
                    parameters.size() == 1 && std::ranges::find(candidate.kept, *parameters.begin()) != candidate.kept.end())
                    candidate.rest.static_literals.push_back(literal);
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
    void restrict_kept_variables(const Body& rest, const urd::Store<urd::sequence<formalism::ParameterPosition>>& kept, Body& projected)
    {
        for (const auto variable : kept)
            for (const auto literal : rest.static_literals)
                if (const auto parameters = parameters_of(literal);
                    urd::resolve(literal, m_context->destination()).polarity() && parameters.contains(variable) && parameters.size() > 1)
                    projected.static_literals.push_back(domain_literal(literal, variable));
    }

    /// The terms of a static atom, by key.
    [[nodiscard]] static urd::Store<urd::sequence<formalism::Term>> pattern_of(formalism::AtomView<LiftedTag, formalism::StaticTag> atom)
    {
        auto pattern = urd::Store<urd::sequence<formalism::Term>> {};
        for (const auto term : atom.terms())
            // ponytail: urd::assign writes std::variants, not a Store's flat variant; the term's key written by hand.
            std::visit(
                [&pattern](const auto& alternative)
                {
                    if constexpr (std::same_as<std::remove_cvref_t<decltype(alternative)>, formalism::ParameterPosition>)
                        pattern.emplace_back(alternative);
                    else
                        pattern.emplace_back(alternative.index());
                },
                term);
        return pattern;
    }

    /// A literal over the variable alone that admits the objects that the static literal admits at the variable, created on
    /// demand (its predicate and literal the first time it is asked for, then the same one).
    StaticLiteral domain_literal(StaticLiteral literal, formalism::ParameterPosition variable)
    {
        const auto atom = urd::resolve(literal, m_context->destination()).atom();
        const auto key = std::pair(atom.index(), variable);
        if (const auto it = m_domain_literals.find(key); it != m_domain_literals.end())
            return it->second;

        auto predicate = formalism::checkout<formalism::Predicate<formalism::StaticTag>>(m_context->builder());
        predicate->name = "__tyr_domain_" + std::to_string(m_domain_literals.size());
        predicate->arity = 1;
        const auto new_predicate = m_context->destination().insert(*predicate, m_context->builder()).first.index();
        urd::append(m_program->static_predicates, m_context->destination().view(new_predicate));

        const auto pattern = pattern_of(atom);
        const auto atom_parameters = formalism::collect_parameters(atom);
        const auto sigma = Substitution(urd::Store<urd::sequence<formalism::ParameterPosition>>(atom_parameters.begin(), atom_parameters.end()));

        auto objects = urd::Store<urd::set<urd::index<formalism::Object>>> {};
        for (const auto binding : rows(*m_static_facts, atom.predicate()))
        {
            auto element = urd::Store<urd::sequence<formalism::Term>> {};
            for (const auto object : binding.template get<urd::index<formalism::Object>>())
                element.emplace_back(object);
            if (const auto match = formalism::unification::match(pattern, element, sigma))
            {
                const auto& value = (*match)[variable];
                URD_ASSUME(value.has_value());  ///< The variable occurs in the matched atom.
                const auto object = formalism::unification::object(*value);
                if (objects.insert(object).second)
                {
                    auto domain_binding = formalism::checkout<ygg::Row<formalism::Predicate<formalism::StaticTag>>>(m_context->builder());
                    domain_binding->relation = m_context->destination().view(new_predicate);
                    domain_binding->values.push_back(object.value);
                    auto ground_atom = formalism::checkout<formalism::Atom<GroundTag, formalism::StaticTag>>(m_context->builder());
                    ground_atom->row = m_context->destination().insert(*domain_binding, m_context->builder()).first;
                    urd::append(m_program->static_atoms, m_context->destination().insert(*ground_atom, m_context->builder()).first);
                }
            }
        }

        const auto result = create_literal<formalism::StaticTag>(new_predicate, { variable });
        m_domain_literals.emplace(key, result);
        return result;
    }

    /// A literal over a new derived predicate, the projection's, of the kept variables.
    DerivedLiteral create_projection_atom(const urd::Store<urd::sequence<formalism::ParameterPosition>>& kept)
    {
        auto predicate = formalism::checkout<formalism::Predicate<formalism::DerivedTag>>(m_context->builder());
        predicate->name = "__tyr_projection_" + std::to_string(m_num_projections++);
        predicate->arity = kept.size();
        const auto new_predicate = m_context->destination().insert(*predicate, m_context->builder()).first.index();
        urd::append(m_program->derived_predicates, m_context->destination().view(new_predicate));
        return create_literal<formalism::DerivedTag>(new_predicate, kept);
    }

    template<formalism::FactKind F>
    urd::data<formalism::Literal<LiftedTag, F>> create_literal(urd::index<formalism::Predicate<F>> predicate,
                                                               const urd::Store<urd::sequence<formalism::ParameterPosition>>& parameters)
    {
        auto atom = formalism::checkout<formalism::Atom<LiftedTag, F>>(m_context->builder());
        const auto& destination = m_context->destination();
        atom->parameters = destination.view(m_parameters);
        atom->predicate = destination.view(predicate);
        for (const auto parameter : parameters)
            urd::assign(atom->terms.emplace_back(), formalism::Term(parameter));
        return urd::data<formalism::Literal<LiftedTag, F>>(m_context->destination().insert(*atom, m_context->builder()).first.index(), true);
    }

    /// The atom with each parameter renumbered to its position among the emitted rule's variables, its `parameters`.
    template<formalism::FactKind F>
    urd::index<formalism::Atom<LiftedTag, F>> renumber(formalism::AtomView<LiftedTag, F> atom,
                                                       const urd::Store<urd::map<formalism::ParameterPosition, formalism::ParameterPosition>>& local,
                                                       urd::index<formalism::Parameters> parameters)
    {
        auto data = formalism::checkout<formalism::Atom<LiftedTag, F>>(m_context->builder());
        const auto& destination = m_context->destination();
        data->parameters = destination.view(parameters);
        data->predicate = atom.predicate();
        for (const auto term : atom.terms())
        {
            const auto value = urd::detail::as_member<formalism::Term>(term);
            urd::assign(data->terms.emplace_back(),
                        formalism::unification::is_parameter(value) ? formalism::Term(local.at(formalism::unification::parameter(value))) : value);
        }
        return m_context->destination().insert(*data, m_context->builder()).first.index();
    }

    template<formalism::FactKind F>
    urd::data<formalism::Literal<LiftedTag, F>> renumber(const urd::data<formalism::Literal<LiftedTag, F>>& literal,
                                                         const urd::Store<urd::map<formalism::ParameterPosition, formalism::ParameterPosition>>& local,
                                                         urd::index<formalism::Parameters> parameters)
    { return urd::data<formalism::Literal<LiftedTag, F>>(renumber(m_context->destination().view(literal.atom), local, parameters), literal.polarity); }

    /// The rule over the variables that its body uses, in action rule order, and the action rule position of each of them.
    std::pair<urd::index<formalism::Rule<LiftedTag>>, urd::Store<urd::sequence<ygg::uint_t>>>
    emit_rule(const urd::Store<urd::sequence<urd::index<formalism::Variable>>, urd::flat>& variables,
              const Body& body,
              const RuleHeads& heads,
              formalism::RuleCostView<LiftedTag> cost)
    {
        auto positions = urd::Store<urd::sequence<ygg::uint_t>> {};
        for (const auto parameter : parameters_of(body))
            positions.push_back(parameter.value);
        std::ranges::sort(positions);
        auto local = urd::Store<urd::map<formalism::ParameterPosition, formalism::ParameterPosition>> {};
        for (size_t i = 0; i < positions.size(); ++i)
            local.emplace(formalism::ParameterPosition(positions[i]), formalism::ParameterPosition(static_cast<ygg::uint_t>(i)));

        auto condition = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(m_context->builder());
        for (const auto position : positions)
            urd::append(condition->variables, m_context->destination().view(variables[position]));
        auto parameters = formalism::checkout<formalism::Parameters>(m_context->builder());
        parameters->variables = condition->variables;
        const auto rule_parameters = m_context->destination().insert(*parameters, m_context->builder()).first.index();
        for (const auto literal : body.static_literals)
            urd::append(urd::builder_of(condition->static_literals, m_context->builder()).elements, renumber(literal, local, rule_parameters));
        for (const auto literal : body.fluent_literals)
            urd::append(urd::builder_of(condition->fluent_literals, m_context->builder()).elements, renumber(literal, local, rule_parameters));
        for (const auto literal : body.derived_literals)
            urd::append(urd::builder_of(condition->derived_literals, m_context->builder()).elements, renumber(literal, local, rule_parameters));
        const auto new_condition = m_context->destination().insert(*condition, m_context->builder()).first;

        auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(m_context->builder());
        urd::extend(rule->variables, new_condition.variables());
        rule->body = new_condition;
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
    size_t m_num_projections = 0;
    /// The number of objects that the static literals of the rule being split admit at each of its variables.
    std::vector<double> m_num_objects;
    /// The projections of the rule being split.
    urd::Store<urd::sequence<SharedProjection>> m_projections;
    /// The variables of the rule being split: the parameters of the atoms built for it before they are renumbered.
    urd::index<formalism::Parameters> m_parameters;
    urd::Store<urd::map<std::pair<urd::index<formalism::Atom<LiftedTag, formalism::StaticTag>>, formalism::ParameterPosition>, StaticLiteral>>
        m_domain_literals;
};

}

formalism::ProgramView<LiftedTag> split_rules(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository, RuleSplitting& splitting)
{
    auto builder = formalism::Builder {};
    auto context = formalism::GroundingContext { builder, repository };
    auto result = formalism::checkout<formalism::Program<LiftedTag>>(builder);
    formalism::list_except_rules(program, *result);
    // The static predicates come first in the repository, as the fact sets require.
    // The program's own static predicates and atoms: the result's, copied within this repository.
    auto static_facts = TaggedFactSets<formalism::StaticTag>(program.template predicates<formalism::StaticTag>(), repository);
    for (const auto atom : program.template atoms<formalism::StaticTag>())
        insert(static_facts, atom.row().index());
    auto splitter = Splitter(*result, splitting, context, static_facts);
    // Only rules of the program are inserted: rule workspaces are indexed by rule.
    for (const auto rule : program.rules())
    {
        auto heads = Splitter::RuleHeads {};
        boost::mp11::mp_for_each<MutableTags>(
            [&]<typename F>(F)
            {
                for (const auto head : rule.template heads<F>())
                    heads.template get<F>().push_back(head.index());
            });
        auto rules = splitter.split(rule, heads);
        if (rules.empty())
            rules.push_back(rule.index());  // The rule as it is: the output's layer stands on the source's.
        for (const auto output_rule : rules)
            urd::append(result->rules, repository.view(output_rule));
        splitting.rules.emplace(rule.index(), std::move(rules));
    }

    return repository.insert(*result, builder).first;
}

}
