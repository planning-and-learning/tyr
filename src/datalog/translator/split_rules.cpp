// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/translator/split_rules.hpp"

#include "../../formalism/analysis/cardinality.hpp"
#include "common.hpp"

namespace tyr::datalog
{
using namespace translator;

namespace
{
using formalism::collect_head_parameters;
using formalism::analysis::detail::estimate_cardinality;

/// Whether the literal restricts its variables to its facts.
bool is_relation(formalism::LiteralView<LiftedTag, formalism::StaticTag> literal) { return literal.polarity() && !variables_of(literal).empty(); }

formalism::analysis::detail::Columns labels_of(const Variables& variables)
{
    auto result = formalism::analysis::detail::Columns {};
    std::ranges::transform(variables, std::inserter(result, result.end()), label_of);
    return result;
}

/// Chooses the splitting of a rule, in the notation of split_rules. All rules are over the variables of the source rule.
///
/// It restricts the splittings, and does not search all of the remaining ones:
/// 1. It projects v only if P has a literal of M, V(R) is not a subset of V(P), and |K| <= 2.
/// 2. For each group, it projects the variable with the smallest |K| until there is none, which yields the bodies B = B_0, B_1, ..., B_n of the main rule and
///    P_1, ..., P_n of the projection rules. It keeps the first i that minimizes E(B_i) + E(P_1) + ... + E(P_i).
/// 3. It compares two partitions of H only: a single group, and a group for each set of variables of a head, with a group merged into another one whose main
///    rule keeps all of its variables. It takes the second one if its E is lower.
///
/// Since step 2 includes i = 0, the result g satisfies
///
///     min over all s of E(s)  <=  E(g)  <=  E(r),
///
/// so that by the estimate splitting never makes a rule worse, but there is no bound on E(g) relative to the optimum. It can miss the optimum by the order of
/// the variables (2), the bound on |K| (1), and the partitions (3), and the optimum of E can differ from that of N by the estimate and by F.
class GreedySplitting
{
public:
    /// The repository also gets the rules that are not chosen.
    GreedySplitting(RuleView rule,
                    formalism::Repository& repository,
                    const TaggedFactSets<formalism::StaticTag>& static_facts,
                    ygg::FreeScratchRelations& scratch) :
        m_factory(repository),
        m_scratch(&scratch),
        m_relations(match_literals(rule, static_facts, scratch)),
        m_num_objects(repository.template size<formalism::Object>())
    {
    }

    RuleSplit split(RuleView rule)
    {
        auto together = project_greedily(rule);
        // Only the heads that use a variable without a precondition bind it, so they stay together.
        if (variables_of(rule.body()).size() < rule.variables().size())
            return together;

        auto separate = split_heads(rule);
        return separate.main_rules.size() > 1 && estimate(separate) < estimate(together) ? separate : together;
    }

private:
    /// A projection onto more variables can derive far more atoms than it saves.
    static constexpr size_t max_kept_variables = 2;

    /// Whether a literal belongs to P: it has v, or it is static and its variables all occur in the literals with v.
    template<formalism::FactKind F>
    static bool is_projected(formalism::LiteralView<LiftedTag, F> literal, Variable v, const Variables& covered)
    {
        const auto variables = variables_of(literal);
        return variables.contains(v) || (std::same_as<F, formalism::StaticTag> && !variables.empty() && covered.includes(variables));
    }

    /// V(P).
    static Variables covered_variables(RuleView rule, Variable v)
    {
        auto result = Variables {};
        formalism::for_each_literal(rule.body(),
                                    [&](const auto literal)
                                    {
                                        if (const auto variables = variables_of(literal); variables.contains(v))
                                            result |= variables;
                                    });
        return result;
    }

    /// K, if projecting v is allowed.
    static std::optional<Variables> kept_variables(RuleView rule, Variable v)
    {
        const auto covered = covered_variables(rule, v);
        auto needed = Variables {};
        auto is_static = true;
        formalism::for_each_literal(rule.body(),
                                    [&]<formalism::FactKind F>(const formalism::LiteralView<LiftedTag, F> literal)
                                    {
                                        if (!is_projected(literal, v, covered))
                                            needed |= variables_of(literal);
                                        else if constexpr (!std::same_as<F, formalism::StaticTag>)
                                            is_static = false;
                                    });
        if (is_static || covered.includes(needed))
            return std::nullopt;
        needed |= ordered(collect_head_parameters(rule));
        auto K = covered;
        K &= needed;
        return K.size() <= max_kept_variables ? std::optional(std::move(K)) : std::nullopt;
    }

    /// H <- R + {p(K)}, and p(K) <- P. Static literals cost nothing: both rules keep those that restrict a variable of K.
    std::pair<RuleView, RuleView> project(RuleView rule, Variable v, const Variables& K)
    {
        const auto covered = covered_variables(rule, v);
        const auto P = m_factory.create_condition(
            rule.variables(),
            [&](auto& condition) { m_factory.append_literals(condition, rule.body(), [&](const auto literal) { return is_projected(literal, v, covered); }); });
        const auto projection = m_factory.create_projection(P, K).first;
        const auto stays = [&]<formalism::FactKind F>(const formalism::LiteralView<LiftedTag, F> literal)
        {
            const auto variables = variables_of(literal);
            const auto restricts_kept = std::same_as<F, formalism::StaticTag> && variables.size() == 1 && K.includes(variables);
            return restricts_kept || !is_projected(literal, v, covered);
        };
        const auto R = m_factory.create_condition(rule.variables(),
                                                  [&](auto& condition)
                                                  {
                                                      m_factory.append_literals(condition, rule.body(), stays);
                                                      m_factory.append_literal(condition, projection.template heads<formalism::DerivedTag>().front().index());
                                                  });
        return { m_factory.replace_condition(rule, R), projection };
    }

    /// The rule and its projections after the number of steps with the lowest E(B_i) + E(P_1) + ... + E(P_i). Each step projects the variable with the
    /// smallest K.
    RuleSplit project_greedily(RuleView rule)
    {
        auto current = RuleSplit { { rule }, {} };
        auto best = current;
        auto lowest = estimate(rule);
        auto projections = 0.0;
        while (true)
        {
            auto& main = current.main_rules.front();
            auto next = std::optional<std::pair<Variable, Variables>> {};
            for (const auto v : variables_of(main.body()))
                if (!ordered(collect_head_parameters(rule)).contains(v))
                    if (auto K = kept_variables(main, v); K && (!next || K->size() < next->second.size()))
                        next.emplace(v, std::move(*K));
            if (!next)
                return best;
            const auto [rest, projection] = project(main, next->first, next->second);
            main = rest;
            current.projections.push_back(projection);
            projections += estimate(projection);
            if (const auto total = estimate(rest) + projections; total < lowest)
            {
                best = current;
                lowest = total;
            }
        }
    }

    /// One main rule for each set of variables of a head, or for those of a main rule that keeps all of its variables.
    RuleSplit split_heads(RuleView rule)
    {
        auto groups = urd::Store<urd::sequence<RuleSplit>> {};
        auto seen = urd::Store<urd::set<Variables>> {};
        formalism::for_each_head(rule,
                                 [&](const auto head)
                                 {
                                     const auto variables = variables_of(head);
                                     if (!seen.insert(variables).second)
                                         return;
                                     const auto is_in_group = [&](const auto other) { return variables_of(other) == variables; };
                                     groups.push_back(project_greedily(m_factory.create_rule(rule.body(), rule, is_in_group)));
                                 });
        std::ranges::stable_sort(groups, std::ranges::greater {}, [](const auto& group) { return variables_of(group.main_rules.front().body()).size(); });

        auto result = RuleSplit {};
        for (const auto& group : groups)
        {
            const auto main = group.main_rules.front();
            const auto variables = variables_of(main.body());
            const auto wider = std::ranges::find_if(result.main_rules, [&](const auto other) { return variables_of(other.body()).includes(variables); });
            if (wider != result.main_rules.end())
            {
                *wider =
                    m_factory.create_rule(wider->body(), rule, [&](const auto head) { return has_head(*wider, head.index()) || has_head(main, head.index()); });
                continue;
            }
            result.main_rules.push_back(main);
            result.projections.insert(result.projections.end(), group.projections.begin(), group.projections.end());
        }
        return result;
    }

    template<formalism::FactKind F>
    static bool has_head(RuleView rule, urd::index<formalism::Atom<LiftedTag, F>> atom)
    {
        return std::ranges::any_of(rule.template heads<F>(), [&](const auto head) { return head.index() == atom; });
    }

    /// E(s): equal projections count once.
    [[nodiscard]] double estimate(const RuleSplit& splitting) const
    {
        auto counted = urd::Store<urd::set<ygg::uint_t>, urd::sorted> {};
        auto result = 0.0;
        for (const auto rule : splitting.main_rules)
            result += estimate(rule);
        for (const auto rule : splitting.projections)
            if (counted.insert(rule.index().value).second)
                result += estimate(rule);
        return result;
    }

    /// E(B).
    [[nodiscard]] double estimate(RuleView rule) const
    { return estimate_cardinality(labels_of(variables_of(rule.body())), relations_of(rule), m_num_objects, *m_scratch); }

    using Relations = urd::Store<urd::map<urd::index<formalism::Atom<LiftedTag, formalism::StaticTag>>, relational::Relation>, urd::sorted>;

    static Relations match_literals(RuleView rule, const TaggedFactSets<formalism::StaticTag>& static_facts, ygg::FreeScratchRelations& scratch)
    {
        auto result = Relations {};
        for (const auto literal : rule.body().template literals<formalism::StaticTag>())
            if (is_relation(literal))
                result.emplace(literal.atom().index(), relation_of(literal, static_facts, scratch));
        return result;
    }

    [[nodiscard]] urd::Store<urd::sequence<std::reference_wrapper<const relational::Relation>>> relations_of(RuleView rule) const
    {
        auto result = urd::Store<urd::sequence<std::reference_wrapper<const relational::Relation>>> {};
        for (const auto literal : rule.body().template literals<formalism::StaticTag>())
            if (is_relation(literal))
                result.emplace_back(m_relations.at(literal.atom().index()));
        return result;
    }

    RuleFactory m_factory;
    ygg::FreeScratchRelations* m_scratch;
    /// The static facts that the positive static literals of the source rule match: its splittings have no others.
    Relations m_relations;
    size_t m_num_objects;
};

}

urd::Store<urd::sequence<RuleSplit>> split_rules(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository)
{
    auto result = urd::Store<urd::sequence<RuleSplit>> {};
    auto scratch = ygg::FreeScratchRelations {};
    const auto static_facts = static_facts_of(program, repository);
    for (const auto rule : program.rules())
    {
        const auto source = repository.view(rule.index());
        result.push_back(can_split(rule) ? GreedySplitting(source, repository, static_facts, scratch).split(source) : RuleSplit { { source }, {} });
    }
    return result;
}

}
