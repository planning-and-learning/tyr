// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/datalog/analysis/stratification.hpp"

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/expression_properties.hpp"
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
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/graphs/csr_graph.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vefr/algorithms.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::formalism::analysis
{
namespace
{
/// A fluent or derived predicate, or a fluent function.
struct Relation;
using Vertex = urd::index<Relation>;

/// The vertices of the dependency graph: the fluent predicates, then the derived predicates, then the fluent functions.
struct RelationVertexMap
{
    size_t num_fluent_predicates;
    size_t num_derived_predicates;
    size_t num_functions;

    [[nodiscard]] Vertex vertex(urd::index<formalism::Predicate<formalism::FluentTag>> predicate) const { return Vertex(predicate.value); }

    [[nodiscard]] Vertex vertex(urd::index<formalism::Predicate<formalism::DerivedTag>> predicate) const
    { return Vertex(static_cast<ygg::uint_t>(num_fluent_predicates + predicate.value)); }

    [[nodiscard]] Vertex vertex(urd::index<formalism::Function<formalism::FluentTag>> function) const
    { return Vertex(static_cast<ygg::uint_t>(num_fluent_predicates + num_derived_predicates + function.value)); }

    [[nodiscard]] size_t size() const { return num_fluent_predicates + num_derived_predicates + num_functions; }
};

/// A rule's head relation depends on a relation of its body, negatively where the literal is negated.
struct Dependency
{
    Vertex body;
    Vertex head;
    bool negative;
};

template<TaskKind Kind>
void add_body_dependencies(formalism::RuleView<Kind> rule, Vertex head, const RelationVertexMap& vertices, urd::Sequence<Dependency>& dependencies)
{
    const auto add_literal_dependency = [&](const auto literal)
    { dependencies.push_back({ vertices.vertex(literal.atom().predicate().index()), head, !literal.polarity() }); };
    for (const auto literal : rule.body().literals(formalism::FluentTag {}))
        add_literal_dependency(literal);
    for (const auto literal : rule.body().literals(formalism::DerivedTag {}))
        add_literal_dependency(literal);

    auto reads = urd::Set<formalism::FunctionTermView<Kind, formalism::FluentTag>> {};
    for (const auto constraint : rule.body().numeric_constraints())
        formalism::collect_fterms(constraint, reads);
    for (const auto term : reads)
        dependencies.push_back({ vertices.vertex(term.function().index()), head, false });
}

template<TaskKind Kind, formalism::FactKind F>
Vertex head_vertex(formalism::AtomView<Kind, F> head, const RelationVertexMap& vertices)
{ return vertices.vertex(head.predicate().index()); }

template<TaskKind Kind>
urd::Sequence<Dependency> collect_dependencies(formalism::ProgramView<Kind> program, const RelationVertexMap& vertices)
{
    auto result = urd::Sequence<Dependency> {};
    for (const auto rule : program.rules())
        formalism::for_each_head(rule, [&](const auto head) { add_body_dependencies(rule, head_vertex(head, vertices), vertices, result); });
    return result;
}

/// The least stratum of each relation: at least that of each relation it depends on, and a higher one than those it
/// depends on negatively. Throws if a relation depends negatively on itself.
auto compute_relation_strata(urd::Sequence<Dependency> dependencies, std::size_t num_relations)
{
    using Edge = std::pair<Vertex, Vertex>;
    using DependencyGraph = urd::Store<urd::graph<Vertex>, urd::frozen>;

    auto edges = urd::Sequence<Edge> {};
    for (const auto& dependency : dependencies)
        edges.emplace_back(dependency.head, dependency.body);
    // An edge leads to what a relation depends on, so a component is numbered after all it depends on.
    auto [num_components, component] = vefr::strong_components(DependencyGraph(urd::graph_data<Edge> { num_relations, edges }));

    auto strata = urd::Sequence<ygg::uint_t>(num_components, 0);
    std::ranges::sort(dependencies, {}, [&](const Dependency& dependency) { return component[dependency.head]; });
    for (const auto& [body, head, negative] : dependencies)
    {
        if (negative && component[body] == component[head])
            throw std::runtime_error("The program is not stratifiable: a relation depends negatively on itself.");
        strata[component[head]] = std::max(strata[component[head]], strata[component[body]] + (negative ? 1U : 0U));
    }

    auto result = urd::Sequence<ygg::uint_t> {};
    for (std::size_t relation = 0; relation < num_relations; ++relation)
        result.push_back(strata[component[Vertex(static_cast<ygg::uint_t>(relation))]]);
    return result;
}

template<TaskKind Kind>
void bucket_rules_by_stratum(formalism::ProgramView<Kind> program,
                             const RelationVertexMap& vertices,
                             const urd::Sequence<ygg::uint_t>& relation_stratum,
                             urd::Sequence<RuleStratum<Kind>>& buckets)
{
    for (const auto rule : program.rules())
    {
        auto stratum = std::optional<ygg::uint_t> {};
        formalism::for_each_head(rule,
                                 [&](const auto head)
                                 {
                                     const auto head_stratum = relation_stratum[head_vertex(head, vertices).value];
                                     if (stratum && *stratum != head_stratum)
                                         throw std::runtime_error("bucket_rules_by_stratum: the heads of a rule must share a stratum.");
                                     stratum = head_stratum;
                                 });
        // A rule without heads derives nothing: no stratum evaluates it (it is queried, datalog::Stepper).
        if (stratum)
            buckets[*stratum].push_back(rule.index());
    }
}

}  // namespace

template<TaskKind Kind>
RuleStrata<Kind> compute_rule_stratification(formalism::ProgramView<Kind> program)
{
    const auto vertices = RelationVertexMap {
        program.predicates(formalism::FluentTag {}).size(),
        program.predicates(formalism::DerivedTag {}).size(),
        program.functions(formalism::FluentTag {}).size(),
    };

    const auto relation_stratum = compute_relation_strata(collect_dependencies(program, vertices), vertices.size());

    const auto num_strata = relation_stratum.empty() ? 1U : *std::ranges::max_element(relation_stratum) + 1;
    auto buckets = urd::Sequence<RuleStratum<Kind>>(num_strata);
    bucket_rules_by_stratum(program, vertices, relation_stratum, buckets);

    auto out = RuleStrata<Kind> {};
    out.data = std::move(buckets);

    return out;
}

template RuleStrata<GroundTag> compute_rule_stratification(formalism::ProgramView<GroundTag> program);
template RuleStrata<LiftedTag> compute_rule_stratification(formalism::ProgramView<LiftedTag> program);
}
