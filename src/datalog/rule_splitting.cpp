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
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/unification/term_operations.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <boost/mp11.hpp>
#include <concepts>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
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

using Rule = RuleSplitting::Rule;
using Variable = formalism::ParameterPosition;
using Variables = std::set<Variable>;
template<formalism::FactKind F>
using AtomIndex = urd::index<formalism::Atom<LiftedTag, F>>;
template<formalism::FactKind F>
using LiteralData = urd::data<formalism::Literal<LiftedTag, F>>;

/// p(K) <- P, for a predicate p that is chosen when the rule is emitted.
struct Projection;

/// The objects that a static literal of the rest of a rule admits at a variable that a projection keeps.
struct Domain
{
    LiteralData<formalism::StaticTag> literal;
    Variable variable;

    friend bool operator==(const Domain&, const Domain&) = default;
};

/// A literal of a rule body, over the variables of the source rule.
struct Literal
{
    std::variant<LiteralData<formalism::StaticTag>,
                 LiteralData<formalism::FluentTag>,
                 LiteralData<formalism::DerivedTag>,
                 Domain,
                 std::shared_ptr<const Projection>>
        value;
    Variables variables;

    [[nodiscard]] const auto* static_literal() const { return std::get_if<LiteralData<formalism::StaticTag>>(&value); }
    [[nodiscard]] bool is_static() const { return static_literal() || std::holds_alternative<Domain>(value); }
    [[nodiscard]] const Projection* projection() const
    {
        const auto* result = std::get_if<std::shared_ptr<const Projection>>(&value);
        return result ? result->get() : nullptr;
    }
};

using Body = std::vector<Literal>;

struct Projection
{
    Body body;
    Variables kept;
};

struct Head
{
    std::variant<AtomIndex<formalism::FluentTag>, AtomIndex<formalism::DerivedTag>> atom;
    Variables variables;
};

using Heads = std::vector<Head>;
/// The variables of a source rule.
using Names = std::vector<urd::index<formalism::Variable>>;

struct MainRule
{
    Heads heads;
    Body body;
};

/// The main rules, whose bodies hold the projection rules.
using Splitting = std::vector<MainRule>;

bool operator==(const Projection& lhs, const Projection& rhs);

bool operator==(const Literal& lhs, const Literal& rhs)
{ return lhs.projection() && rhs.projection() ? *lhs.projection() == *rhs.projection() : lhs.value == rhs.value; }

bool operator==(const Projection& lhs, const Projection& rhs) { return lhs.kept == rhs.kept && lhs.body == rhs.body; }

template<typename Range>
Variables variables_of(const Range& elements)
{
    auto result = Variables {};
    for (const auto& element : elements)
        result.insert(element.variables.begin(), element.variables.end());
    return result;
}

template<typename View>
Variables variables_of_view(View view)
{
    const auto parameters = formalism::collect_parameters(view);
    return Variables(parameters.begin(), parameters.end());
}

bool is_subset(const Variables& lhs, const Variables& rhs) { return std::ranges::includes(rhs, lhs); }

/// Moves the elements that satisfy the predicate to the end of `target`.
template<typename Predicate>
void move_if(Body& source, Body& target, Predicate predicate)
{
    const auto moved = std::ranges::stable_partition(source, std::not_fn(predicate));
    std::ranges::move(moved, std::back_inserter(target));
    source.erase(moved.begin(), moved.end());
}

/// The static facts of the program.
class StaticFacts
{
public:
    using Tuples = urd::Store<urd::set<std::vector<ygg::uint_t>>>;

    StaticFacts(const TaggedFactSets<formalism::StaticTag>& facts, const formalism::Repository& repository) : m_facts(&facts), m_repository(&repository) {}

    /// The facts that match the literal's atom, projected to the given ones of its variables.
    [[nodiscard]] Tuples project(const LiteralData<formalism::StaticTag>& literal, const Variables& variables) const
    {
        const auto atom = m_repository->view(literal.atom);
        auto constants = std::vector<std::pair<size_t, ygg::uint_t>> {};
        auto positions = std::map<Variable, size_t> {};
        auto repeated = std::vector<std::pair<size_t, size_t>> {};
        for (size_t i = 0; const auto term : atom.terms())
        {
            const auto value = urd::detail::as_member<formalism::Term>(term);
            if (!formalism::unification::is_parameter(value))
                constants.emplace_back(i, formalism::unification::object(value).value);
            else if (const auto [it, inserted] = positions.emplace(formalism::unification::parameter(value), i); !inserted)
                repeated.emplace_back(it->second, i);
            ++i;
        }

        auto result = Tuples {};
        auto fact = std::vector<ygg::uint_t> {};
        for (const auto row : rows(*m_facts, atom.predicate()))
        {
            fact.clear();
            for (const auto object : row.template get<urd::index<formalism::Object>>())
                fact.push_back(object.value);
            if (std::ranges::any_of(constants, [&](const auto& entry) { return fact[entry.first] != entry.second; })
                || std::ranges::any_of(repeated, [&](const auto& entry) { return fact[entry.first] != fact[entry.second]; }))
                continue;
            auto tuple = std::vector<ygg::uint_t> {};
            for (const auto variable : variables)
                tuple.push_back(fact[positions.at(variable)]);
            result.insert(std::move(tuple));
        }
        return result;
    }

private:
    const TaggedFactSets<formalism::StaticTag>* m_facts;
    const formalism::Repository* m_repository;
};

/// Chooses the splitting of a rule, in the notation of split_rules.
class GreedySplitting
{
public:
    GreedySplitting(const Body& body, size_t num_variables, size_t num_objects, const StaticFacts& facts) :
        m_facts(&facts),
        m_first(num_variables, static_cast<double>(num_objects))
    {
        for (const auto& literal : body)
            tighten(m_first, literal, literal.variables, {});
    }

    [[nodiscard]] Splitting split(const Heads& heads, const Body& body) const
    {
        auto together = Splitting { { heads, project_greedily(heads, body) } };
        // Only the heads that use a variable without a precondition bind it, so they stay together.
        if (variables_of(body).size() < m_first.size())
            return together;

        auto separate = Splitting {};
        for (auto& group : group_by_variables(heads, body))
        {
            auto group_body = project_greedily(group, body);
            separate.push_back({ std::move(group), std::move(group_body) });
        }
        separate = merge(std::move(separate));
        return separate.size() > 1 && estimate(separate) < estimate(together) ? separate : together;
    }

private:
    /// A projection onto more variables can derive far more atoms than it saves.
    static constexpr size_t max_kept_variables = 2;

    /// The body R + {p(K)}, p(K) last, that remains when v is projected away, if that is allowed.
    [[nodiscard]] static std::optional<Body> project(Variable v, const Variables& heads, const Body& body)
    {
        auto P = Body {};
        auto R = body;
        move_if(R, P, [&](const auto& literal) { return literal.variables.contains(v); });
        if (std::ranges::all_of(P, &Literal::is_static))
            return std::nullopt;
        const auto covered = variables_of(P);
        move_if(R, P, [&](const auto& literal) { return literal.is_static() && !literal.variables.empty() && is_subset(literal.variables, covered); });

        auto needed = variables_of(R);
        if (is_subset(needed, covered))
            return std::nullopt;
        needed.insert(heads.begin(), heads.end());
        auto K = Variables {};
        std::ranges::set_intersection(covered, needed, std::inserter(K, K.end()));
        if (K.size() > max_kept_variables)
            return std::nullopt;

        // Static literals cost nothing: both rules keep what restricts a variable of K.
        for (const auto& literal : P)
            if (literal.static_literal() && literal.variables.size() == 1 && is_subset(literal.variables, K))
                R.push_back(literal);
        for (const auto k : K)
            for (const auto& literal : R)
                if (const auto* data = literal.static_literal(); data && data->polarity && literal.variables.size() > 1 && literal.variables.contains(k))
                    P.push_back({ Domain { *data, k }, { k } });

        R.push_back({ std::make_shared<const Projection>(std::move(P), K), K });
        return R;
    }

    /// Projects the variable with the smallest K while there is one. The body B_i with the lowest E(B_i) + E(P_1) + ... + E(P_i).
    [[nodiscard]] Body project_greedily(const Heads& heads, Body body) const
    {
        const auto head_variables = variables_of(heads);
        auto best = body;
        auto lowest = estimate(body);
        auto projections = 0.0;
        while (true)
        {
            auto next = std::optional<Body> {};
            for (const auto v : variables_of(body))
                if (!head_variables.contains(v))
                    if (auto candidate = project(v, head_variables, body);
                        candidate && (!next || candidate->back().variables.size() < next->back().variables.size()))
                        next = std::move(candidate);
            if (!next)
                return best;
            body = std::move(*next);
            projections += estimate(body.back().projection()->body);
            if (const auto total = estimate(body) + projections; total < lowest)
            {
                best = body;
                lowest = total;
            }
        }
    }

    /// The heads with the same variables, without those that are preconditions.
    [[nodiscard]] static std::vector<Heads> group_by_variables(const Heads& heads, const Body& body)
    {
        auto groups = std::vector<Heads> {};
        for (const auto& head : heads)
        {
            if (std::ranges::any_of(body, [&](const auto& literal) { return is_positive(literal, head); }))
                continue;
            const auto group = std::ranges::find(groups, head.variables, [](const auto& other) { return other.front().variables; });
            (group == groups.end() ? groups.emplace_back() : *group).push_back(head);
        }
        return groups;
    }

    [[nodiscard]] static bool is_positive(const Literal& literal, const Head& head)
    {
        return std::visit(
            [&]<formalism::FactKind F>(const AtomIndex<F>& atom)
            {
                const auto* data = std::get_if<LiteralData<F>>(&literal.value);
                return data && data->polarity && data->atom == atom;
            },
            head.atom);
    }

    /// Merges each group into one whose main rule keeps all of its variables, if there is one.
    [[nodiscard]] static Splitting merge(Splitting splitting)
    {
        std::ranges::stable_sort(splitting, std::ranges::greater {}, [](const auto& main) { return variables_of(main.body).size(); });
        auto result = Splitting {};
        for (auto& main : splitting)
        {
            const auto wider =
                std::ranges::find_if(result, [&](const auto& other) { return is_subset(variables_of(main.body), variables_of(other.body)); });
            if (wider == result.end())
                result.push_back(std::move(main));
            else
                std::ranges::move(main.heads, std::back_inserter(wider->heads));
        }
        return result;
    }

    /// E(s): equal projections count once.
    [[nodiscard]] double estimate(const Splitting& splitting) const
    {
        auto counted = std::vector<const Projection*> {};
        auto result = 0.0;
        const auto add = [&](const auto& self, const Body& body) -> void
        {
            result += estimate(body);
            for (const auto& literal : body)
                if (const auto* projection = literal.projection();
                    projection && std::ranges::none_of(counted, [&](const auto* other) { return *other == *projection; }))
                {
                    counted.push_back(projection);
                    self(self, projection->body);
                }
        };
        for (const auto& main : splitting)
            add(add, main.body);
        return result;
    }

    /// E(B).
    [[nodiscard]] double estimate(const Body& body) const
    {
        auto m = m_first;
        auto unbound = variables_of(body);
        auto bound = Variables {};
        auto result = 1.0;
        while (!unbound.empty())
        {
            const auto x = *std::ranges::min_element(unbound, {}, [&](const auto variable) { return m[variable.value]; });
            result *= m[x.value];
            unbound.erase(x);
            bound.insert(x);
            for (const auto& literal : body)
                if (literal.variables.contains(x))
                    tighten(m, literal, unbound, bound);
        }
        return result;
    }

    /// Lowers m(x) to d(x | literal, bound) for each of the given variables x that the literal has, if it is static and positive.
    void tighten(std::vector<double>& m, const Literal& literal, const Variables& variables, const Variables& bound) const
    {
        const auto* data = literal.static_literal();
        if (!data || !data->polarity)
            return;
        auto Y = Variables {};
        std::ranges::set_intersection(bound, literal.variables, std::inserter(Y, Y.end()));
        for (const auto x : literal.variables)
        {
            if (!variables.contains(x))
                continue;
            auto Yx = Y;
            Yx.insert(x);
            const auto num_bindings = m_facts->project(*data, Y).size();
            const auto d = num_bindings == 0 ? 0.0 : static_cast<double>(m_facts->project(*data, Yx).size()) / static_cast<double>(num_bindings);
            m[x.value] = std::min(m[x.value], d);
        }
    }

    const StaticFacts* m_facts;
    /// m_1.
    std::vector<double> m_first;
};

/// Adds the rules of splittings to a program.
class Emitter
{
public:
    Emitter(urd::builder<formalism::Program<LiftedTag>, formalism::Repository>& program,
            RuleSplitting& splitting,
            formalism::Builder& builder,
            formalism::Repository& repository,
            const StaticFacts& facts) :
        m_program(&program),
        m_splitting(&splitting),
        m_builder(&builder),
        m_repository(&repository),
        m_facts(&facts)
    {
    }

    /// The main rules, without those that another source rule has: its action achieves their heads as well.
    urd::Store<urd::sequence<Rule>> emit(const Splitting& splitting, const Names& names, formalism::RuleCostView<LiftedTag> cost)
    {
        auto bodies = std::vector<EmittedBody> {};
        for (const auto& main : splitting)
            bodies.push_back(emit_body(main.body, names));
        auto result = urd::Store<urd::sequence<Rule>> {};
        for (size_t i = 0; i < splitting.size(); ++i)
        {
            const auto index = emit_rule(bodies[i],
                                         cost,
                                         [&](auto& rule)
                                         {
                                             for (const auto& head : splitting[i].heads)
                                                 std::visit([&](const auto& atom) { append_head(rule, renumber(atom, bodies[i])); }, head.atom);
                                         });
            if (m_splitting->origins.emplace(index, RuleSplitting::MainOrigin { names.size(), std::move(bodies[i].origin) }).second)
                result.push_back(index);
        }
        return result;
    }

private:
    /// A body over its own variables, in the order of the source rule's.
    struct EmittedBody
    {
        urd::index<formalism::ConjunctiveCondition<LiftedTag>> condition;
        urd::index<formalism::Parameters> parameters;
        std::map<Variable, Variable> local;
        RuleSplitting::Origin origin;
    };

    /// Names the variables as the source rule does, or, without names, by position: then equal bodies of different source rules are the same.
    EmittedBody emit_body(const Body& body, const Names& names)
    {
        auto result = EmittedBody {};
        auto parameters = formalism::checkout<formalism::Parameters>(*m_builder);
        auto condition = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(*m_builder);
        for (const auto variable : variables_of(body))
        {
            const auto position = static_cast<ygg::uint_t>(result.local.size());
            result.local.emplace(variable, Variable(position));
            result.origin.source_positions.push_back(variable.value);
            const auto name = m_repository->view(names.empty() ? positional_name(position) : names[variable.value]);
            urd::append(parameters->variables, name);
            urd::append(condition->variables, name);
        }
        result.parameters = m_repository->insert(*parameters, *m_builder).first.index();

        const auto add = [&]<formalism::FactKind F>(AtomIndex<F> atom, bool polarity)
        {
            const auto literal = LiteralData<F>(atom, polarity);
            if constexpr (std::same_as<F, formalism::StaticTag>)
                urd::append(urd::builder_of(condition->static_literals, *m_builder).elements, literal);
            else if constexpr (std::same_as<F, formalism::FluentTag>)
                urd::append(urd::builder_of(condition->fluent_literals, *m_builder).elements, literal);
            else
                urd::append(urd::builder_of(condition->derived_literals, *m_builder).elements, literal);
        };
        for (const auto& literal : body)
        {
            if (const auto* projection = literal.projection())
            {
                auto [predicate, origin] = emit_projection(*projection);
                const auto atom = create_atom<formalism::DerivedTag>(predicate, literal.variables, result);
                add(atom, true);
                result.origin.projections.emplace_back(atom, std::move(origin));
            }
            else if (const auto* domain = std::get_if<Domain>(&literal.value))
                add(create_atom<formalism::StaticTag>(domain_predicate(*domain), literal.variables, result), true);
            else
                std::visit(
                    [&]<typename T>(const T& data)
                    {
                        if constexpr (requires { data.polarity; })
                            add(renumber(data.atom, result), data.polarity);
                    },
                    literal.value);
        }
        result.condition = m_repository->insert(*condition, *m_builder).first.index();
        return result;
    }

    /// The predicate of the projection, and its rule's origin. Adds the rule if no source rule has an equal one yet.
    std::pair<urd::index<formalism::Predicate<formalism::DerivedTag>>, RuleSplitting::Origin> emit_projection(const Projection& projection)
    {
        auto body = emit_body(projection.body, {});
        auto kept = Variables {};
        for (const auto variable : projection.kept)
            kept.insert(body.local.at(variable));
        const auto [it, inserted] = m_projections.try_emplace(std::pair(body.condition, std::move(kept)));
        if (inserted)
        {
            it->second = create_predicate<formalism::DerivedTag>("__tyr_projection_" + std::to_string(m_projections.size() - 1), projection.kept.size());
            urd::append(m_program->derived_predicates, m_repository->view(it->second));
            auto no_cost = formalism::checkout<formalism::RuleCost<LiftedTag>>(*m_builder);
            const auto head = create_atom<formalism::DerivedTag>(it->second, projection.kept, body);
            const auto rule = emit_rule(body, m_repository->insert(*no_cost, *m_builder).first, [&](auto& data) { append_head(data, head); });
            urd::append(m_program->rules, m_repository->view(rule));
        }
        return { it->second, std::move(body.origin) };
    }

    template<typename AddHeads>
    Rule emit_rule(const EmittedBody& body, formalism::RuleCostView<LiftedTag> cost, AddHeads add_heads)
    {
        const auto condition = m_repository->view(body.condition);
        auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(*m_builder);
        urd::extend(rule->variables, condition.variables());
        rule->body = condition;
        rule->cost = cost;
        add_heads(*rule);
        return m_repository->insert(*rule, *m_builder).first.index();
    }

    template<typename RuleBuilder, formalism::FactKind F>
    void append_head(RuleBuilder& rule, AtomIndex<F> atom) const
    {
        if constexpr (std::same_as<F, formalism::FluentTag>)
            urd::append(rule.fluent_heads, m_repository->view(atom));
        else
            urd::append(rule.derived_heads, m_repository->view(atom));
    }

    /// The static predicate that holds of the domain's objects; equal domains share it.
    urd::index<formalism::Predicate<formalism::StaticTag>> domain_predicate(const Domain& domain)
    {
        auto objects = std::set<ygg::uint_t> {};
        for (const auto& tuple : m_facts->project(domain.literal, { domain.variable }))
            objects.insert(tuple.front());
        const auto [it, inserted] = m_domains.try_emplace(std::move(objects));
        if (inserted)
        {
            it->second = create_predicate<formalism::StaticTag>("__tyr_domain_" + std::to_string(m_domains.size() - 1), 1);
            urd::append(m_program->static_predicates, m_repository->view(it->second));
            for (const auto object : it->first)
            {
                auto row = formalism::checkout<ygg::Row<formalism::Predicate<formalism::StaticTag>>>(*m_builder);
                row->relation = m_repository->view(it->second);
                row->values.push_back(object);
                auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::StaticTag>>(*m_builder);
                atom->row = m_repository->insert(*row, *m_builder).first;
                urd::append(m_program->static_atoms, m_repository->insert(*atom, *m_builder).first);
            }
        }
        return it->second;
    }

    template<formalism::FactKind F>
    urd::index<formalism::Predicate<F>> create_predicate(std::string name, size_t arity)
    {
        auto predicate = formalism::checkout<formalism::Predicate<F>>(*m_builder);
        predicate->name = std::move(name);
        predicate->arity = arity;
        return m_repository->insert(*predicate, *m_builder).first.index();
    }

    urd::index<formalism::Variable> positional_name(ygg::uint_t position)
    {
        auto variable = formalism::checkout<formalism::Variable>(*m_builder);
        variable->name = "?__tyr_" + std::to_string(position);
        return m_repository->insert(*variable, *m_builder).first.index();
    }

    /// The predicate's atom over the given variables of the source rule.
    template<formalism::FactKind F>
    AtomIndex<F> create_atom(urd::index<formalism::Predicate<F>> predicate, const Variables& variables, const EmittedBody& body)
    {
        auto atom = formalism::checkout<formalism::Atom<LiftedTag, F>>(*m_builder);
        atom->parameters = std::as_const(*m_repository).view(body.parameters);
        atom->predicate = std::as_const(*m_repository).view(predicate);
        for (const auto variable : variables)
            urd::assign(atom->terms.emplace_back(), formalism::Term(body.local.at(variable)));
        return m_repository->insert(*atom, *m_builder).first.index();
    }

    /// The source rule's atom over the body's variables.
    template<formalism::FactKind F>
    AtomIndex<F> renumber(AtomIndex<F> source, const EmittedBody& body)
    {
        const auto view = std::as_const(*m_repository).view(source);
        auto atom = formalism::checkout<formalism::Atom<LiftedTag, F>>(*m_builder);
        atom->parameters = std::as_const(*m_repository).view(body.parameters);
        atom->predicate = view.predicate();
        for (const auto term : view.terms())
        {
            const auto value = urd::detail::as_member<formalism::Term>(term);
            urd::assign(atom->terms.emplace_back(),
                        formalism::unification::is_parameter(value) ? formalism::Term(body.local.at(formalism::unification::parameter(value))) : value);
        }
        return m_repository->insert(*atom, *m_builder).first.index();
    }

    urd::builder<formalism::Program<LiftedTag>, formalism::Repository>* m_program;
    RuleSplitting* m_splitting;
    formalism::Builder* m_builder;
    formalism::Repository* m_repository;
    const StaticFacts* m_facts;
    /// The predicates of the emitted projections, by their bodies and the variables that they keep.
    std::map<std::pair<urd::index<formalism::ConjunctiveCondition<LiftedTag>>, Variables>, urd::index<formalism::Predicate<formalism::DerivedTag>>>
        m_projections;
    std::map<std::set<ygg::uint_t>, urd::index<formalism::Predicate<formalism::StaticTag>>> m_domains;
};

/// Whether the rule has no numeric constraints, and a cost without variables.
bool can_split(formalism::RuleView<LiftedTag> rule)
{
    // ponytail: a cost term over the rule's variables keeps the rule whole; renumber the terms to split it too.
    auto cost_parameters = urd::Store<urd::set<Variable>> {};
    for (const auto term : rule.cost().terms())
        formalism::collect_parameters(term, cost_parameters);
    return rule.body().numeric_constraints().empty() && cost_parameters.empty();
}

Heads heads_of(formalism::RuleView<LiftedTag> rule)
{
    auto result = Heads {};
    boost::mp11::mp_for_each<MutableTags>(
        [&]<typename F>(F)
        {
            for (const auto head : rule.template heads<F>())
                result.push_back({ head.index(), variables_of_view(head) });
        });
    return result;
}

Body body_of(formalism::RuleView<LiftedTag> rule)
{
    auto result = Body {};
    const auto add = [&](auto literals)
    {
        for (const auto literal : literals)
            result.push_back({ urd::record(literal), variables_of_view(literal) });
    };
    add(rule.body().template literals<formalism::StaticTag>());
    add(rule.body().template literals<formalism::FluentTag>());
    add(rule.body().template literals<formalism::DerivedTag>());
    return result;
}

}

formalism::ProgramView<LiftedTag> split_rules(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository, RuleSplitting& splitting)
{
    auto builder = formalism::Builder {};
    auto result = formalism::checkout<formalism::Program<LiftedTag>>(builder);
    formalism::list_except_rules(program, *result);
    // The static predicates come first in the repository, as the fact sets require.
    // The program's own static predicates and atoms: the result's, copied within this repository.
    auto static_facts = TaggedFactSets<formalism::StaticTag>(program.template predicates<formalism::StaticTag>(), repository);
    for (const auto atom : program.template atoms<formalism::StaticTag>())
        insert(static_facts, atom.row().index());
    const auto facts = StaticFacts(static_facts, repository);
    auto emitter = Emitter(*result, splitting, builder, repository, facts);
    // Only rules of the program are inserted: rule workspaces are indexed by rule.
    for (const auto rule : program.rules())
    {
        // A rule that is not split stays as it is: the output's layer stands on the source's.
        auto rules = urd::Store<urd::sequence<Rule>> { rule.index() };
        if (const auto heads = heads_of(rule); !heads.empty() && can_split(rule))
        {
            const auto body = body_of(rule);
            auto names = Names {};
            for (const auto variable : rule.body().variables())
                names.push_back(variable.index());
            const auto chosen = GreedySplitting(body, names.size(), repository.template size<formalism::Object>(), facts).split(heads, body);
            if (std::ranges::any_of(chosen, [](const auto& main) { return std::ranges::any_of(main.body, &Literal::projection); }))
                rules = emitter.emit(chosen, names, rule.cost());
        }
        for (const auto output_rule : rules)
            urd::append(result->rules, repository.view(output_rule));
        splitting.rules.emplace(rule.index(), std::move(rules));
    }

    return repository.insert(*result, builder).first;
}

}
