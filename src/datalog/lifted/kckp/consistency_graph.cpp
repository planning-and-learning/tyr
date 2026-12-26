// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/lifted/kckp/consistency_graph.hpp"

#include "../../../formalism/append_condition.hpp"
#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/lifted/kckp/assignment_sets.hpp"
#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/grounder.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/expression_arity.hpp"
#include "tyr/formalism/expression_properties.hpp"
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
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstdint>
#include <iterator>
#include <limits>
#include <numeric>
#include <optional>
#include <type_traits>
#include <urd/graphs.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <urd/store/shape.hpp>
#include <utility>
#include <yggdrasil/core/closed_interval.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::datalog
{
namespace
{
/// The arity by which the k-consistency graph places a literal or constraint: a literal's predicate's, a function
/// term's function's, and a constraint's largest function term's or parameter count, whichever is larger.
template<formalism::FactKind F>
std::size_t kckp_arity(formalism::LiteralView<LiftedTag, F> element)
{ return element.atom().predicate().arity(); }

template<formalism::FactKind F>
std::size_t kckp_arity(formalism::FunctionTermView<LiftedTag, F> element)
{ return element.function().arity(); }

std::size_t kckp_arity(formalism::BooleanOperatorView<LiftedTag> element)
{ return std::max(formalism::max_fterm_arity(element), formalism::collect_parameters(element).size()); }
}

namespace details
{
namespace
{

/// Where a term's object comes from: the vertex's (or the edge's first vertex's) parameter p, the edge's second vertex's
/// parameter q, or a constant; or nowhere, a term of another parameter.
enum class Source : std::uint8_t
{
    p,
    q,
    constant,
    unbound,
};

/// The assignments a check reads, as bits: of one term from source s, and of two terms from sources s and t.
constexpr std::uint16_t single(Source s) noexcept { return static_cast<std::uint16_t>(1U << static_cast<unsigned>(s)); }

constexpr std::uint16_t pair(Source s, Source t) noexcept
{
    const auto first = static_cast<unsigned>(s);
    const auto second = static_cast<unsigned>(t);
    return static_cast<std::uint16_t>(1U << (4U + (3U * std::min(first, second)) + std::max(first, second)));
}

/// A vertex reads its parameter's terms, alone and with each constant, and the constants alone.
constexpr auto at_vertex = static_cast<std::uint16_t>(single(Source::p) | single(Source::constant) | pair(Source::p, Source::constant));
/// An edge reads its literals' terms of p with those of q, and of p or q with each constant: what its vertices do not.
constexpr auto at_edge = static_cast<std::uint16_t>(pair(Source::p, Source::q) | pair(Source::p, Source::constant) | pair(Source::q, Source::constant));
/// A function term's interval at an edge: everything an edge and both its vertices read, and the constants in pairs.
constexpr auto at_edge_interval = static_cast<std::uint16_t>(at_vertex | at_edge | single(Source::q) | pair(Source::constant, Source::constant));

inline std::uint16_t interval_assignments(const Vertex&) noexcept { return at_vertex; }

inline std::uint16_t interval_assignments(const Edge&) noexcept { return at_edge_interval; }

/// Where a term's object comes from at a vertex: its parameter (p) or a constant.
inline Source source_of(const Term& term, const Vertex& vertex) noexcept
{
    if (term.constant)
        return Source::constant;
    return term.value == vertex.parameter_position().value ? Source::p : Source::unbound;
}

/// At an edge: the parameter of its first vertex (p), of its second (q), or a constant.
inline Source source_of(const Term& term, const Edge& edge) noexcept
{
    if (term.constant)
        return Source::constant;
    if (term.value == edge.vi().parameter_position().value)
        return Source::p;
    return term.value == edge.vj().parameter_position().value ? Source::q : Source::unbound;
}

inline urd::index<formalism::Object> object_of(const Term& term, Source from, const Vertex& vertex) noexcept
{ return from == Source::constant ? urd::index<formalism::Object>(term.value) : vertex.object_index(); }

inline urd::index<formalism::Object> object_of(const Term& term, Source from, const Edge& edge) noexcept
{
    if (from == Source::constant)
        return urd::index<formalism::Object>(term.value);
    return from == Source::p ? edge.vi().object_index() : edge.vj().object_index();
}

/// f(assignment) for each assignment `wanted` names of the terms a vertex or an edge binds, the constants included:
/// positions in increasing order, so a pair is sorted as an EdgeAssignment is. f returns false to stop; whether none did.
template<typename Terms, typename GraphStructure, typename F>
inline bool for_each_assignment(const Terms& terms, const GraphStructure& structure, std::uint16_t wanted, F f) noexcept
{
    const auto source = [&](const Term& term) { return source_of(term, structure); };
    const auto object = [&](const Term& term, Source from) { return object_of(term, from, structure); };

    for (size_t i = 0; i < terms.size(); ++i)
    {
        const auto& first = terms[i];
        const auto first_source = source(first);
        if (first_source == Source::unbound)
            continue;
        const auto first_object = object(first, first_source);
        if ((wanted & single(first_source)) != 0 && !f(VertexAssignment(formalism::ParameterPosition(first.position), first_object)))
            return false;
        for (size_t j = i + 1; j < terms.size(); ++j)
        {
            const auto& second = terms[j];
            const auto second_source = source(second);
            if (second_source == Source::unbound || (wanted & pair(first_source, second_source)) == 0)
                continue;
            if (!f(EdgeAssignment(formalism::ParameterPosition(first.position),
                                  first_object,
                                  formalism::ParameterPosition(second.position),
                                  object(second, second_source))))
                return false;
        }
    }
    return true;
}

/// Whether every assignment `wanted` names of the literals filed at `filed` agrees with its literal's polarity.
template<formalism::FactKind T, typename Filed, typename GraphStructure>
inline bool consistent_literals(const Literals<T>& literals,
                                const Filed& filed,
                                const GraphStructure& structure,
                                std::uint16_t wanted,
                                const PredicateAssignmentSets<T>& predicate_assignment_sets) noexcept
{
    for (const auto literal : filed)
    {
        const auto& [predicate, polarity] = literals.heads[literal];
        const auto& set = predicate_assignment_sets.set(predicate);
        if (!for_each_assignment(literals.terms[literal], structure, wanted, [&](const auto& assignment) { return set.at(assignment) == polarity; }))
            return false;
    }
    return true;
}

template<formalism::FactKind T>
inline bool consistent_literals(const Vertex& vertex, const Literals<T>& literals, const PredicateAssignmentSets<T>& predicate_assignment_sets) noexcept
{ return consistent_literals(literals, literals.by_parameter[vertex.parameter_position().value], vertex, at_vertex, predicate_assignment_sets); }

template<formalism::FactKind T>
inline bool consistent_literals(const Edge& edge, const Literals<T>& literals, const PredicateAssignmentSets<T>& predicate_assignment_sets) noexcept
{
    const auto i = edge.vi().parameter_position().value;
    const auto j = edge.vj().parameter_position().value;
    return consistent_literals(literals, literals.by_pair[(std::min(i, j) * literals.arity) + std::max(i, j)], edge, at_edge, predicate_assignment_sets);
}

/// Whether the vertex or edge agrees with the literals of every mutable kind.
template<typename Element>
inline bool consistent_literals(const Element& element, const MutableLiterals& literals, const AssignmentSets& assignment_sets) noexcept
{
    auto result = true;
    literals.for_each_tag([&](auto kind, const auto& kind_literals)
                          { result = result && consistent_literals(element, kind_literals, assignment_sets.get(kind).predicate); });
    return result;
}

/// The interval of function term `term` the assignments a vertex or an edge reads allow.
template<formalism::FactKind T, typename GraphStructure>
inline ygg::ClosedInterval<ygg::float_t> consistent_interval(const FunctionTerms<T>& terms,
                                                             urd::index<formalism::FunctionTerm<LiftedTag, T>> term,
                                                             const GraphStructure& structure,
                                                             const FunctionAssignmentSets<T>& function_assignment_sets)
{
    const auto number = terms.number.at(term);
    const auto& set = function_assignment_sets.set(terms.functions[number]);
    auto bounds = set.at(EmptyAssignment());
    if (empty(bounds))
        return bounds;
    for_each_assignment(terms.terms[number],
                        structure,
                        interval_assignments(structure),
                        [&](const auto& assignment)
                        {
                            bounds = intersect(bounds, set.at(assignment));
                            return !empty(bounds);
                        });
    return bounds;
}

/// The intervals the assignments a vertex or an edge reads allow the expressions of one numeric constraint.
template<typename GraphStructure>
class ConstraintEvaluator
{
public:
    ConstraintEvaluator(const GraphStructure& structure, const ConstraintTerms& terms, const AssignmentSets& assignment_sets) noexcept :
        m_structure(&structure),
        m_terms(&terms),
        m_assignment_sets(&assignment_sets)
    {
    }

    [[nodiscard]] bool is_satisfiable(formalism::BooleanOperatorView<LiftedTag> element) const
    { return apply_existential(element.operation(), interval(element.left_operand()), interval(element.right_operand())); }

private:
    using Interval = ygg::ClosedInterval<ygg::float_t>;

    [[nodiscard]] Interval interval(formalism::FunctionExpressionView<LiftedTag> element) const
    {
        return visit([&](const auto& arg) { return interval(arg); }, element);
    }

    [[nodiscard]] Interval interval(formalism::UnaryOperatorView<LiftedTag, formalism::ArithmeticOperatorKind> element) const
    { return apply(element.operation(), interval(element.operand())); }

    [[nodiscard]] Interval interval(formalism::BinaryOperatorView<LiftedTag, formalism::ArithmeticOperatorKind> element) const
    { return apply(element.operation(), interval(element.left_operand()), interval(element.right_operand())); }

    [[nodiscard]] Interval interval(formalism::MultiOperatorView<LiftedTag, formalism::ArithmeticOperatorKind> element) const
    {
        const auto operands = element.operands();
        return std::accumulate(std::next(operands.begin()),
                               operands.end(),
                               interval(operands.front()),
                               [&](const auto& value, const auto& operand) { return apply(element.operation(), value, interval(operand)); });
    }

    [[nodiscard]] Interval interval(ygg::float_t value) const { return Interval(value, value); }

    /// ?duration: any value (the relaxation does not bound a duration).
    [[nodiscard]] Interval interval(formalism::Duration /*duration*/) const
    { return Interval(-std::numeric_limits<ygg::float_t>::infinity(), std::numeric_limits<ygg::float_t>::infinity()); }

    [[nodiscard]] Interval interval(formalism::FunctionTermView<LiftedTag, formalism::StaticTag> element) const
    { return consistent_interval(m_terms->static_terms, element.index(), *m_structure, m_assignment_sets->get(formalism::StaticTag {}).function); }

    [[nodiscard]] Interval interval(formalism::FunctionTermView<LiftedTag, formalism::FluentTag> element) const
    { return consistent_interval(m_terms->fluent_terms, element.index(), *m_structure, m_assignment_sets->get(formalism::FluentTag {}).function); }

    const GraphStructure* m_structure;
    const ConstraintTerms* m_terms;
    const AssignmentSets* m_assignment_sets;
};

/// Whether a vertex's or an edge's assignments satisfy every numeric constraint (nullary ones are tested separately).
template<typename GraphStructure>
inline bool consistent_numeric_constraints(const GraphStructure& structure,
                                           formalism::BooleanOperatorListView<LiftedTag> numeric_constraints,
                                           const urd::Sequence<ConstraintTerms>& constraint_terms,
                                           const AssignmentSets& assignment_sets)
{
    assert(numeric_constraints.size() == constraint_terms.size());

    for (ygg::uint_t i = 0; i < numeric_constraints.size(); ++i)
        if (!ConstraintEvaluator(structure, constraint_terms[i], assignment_sets).is_satisfiable(numeric_constraints[i]))
            return false;

    return true;
}

}
}

/// An element's terms (a literal's atom's or a function term's), in position order.
template<typename Terms>
static urd::Sequence<details::Term> terms_of(const Terms& terms)
{
    auto result = urd::Sequence<details::Term>();
    for (ygg::uint_t position = 0; position < terms.size(); ++position)
        visit(
            [&]<typename Alternative>(const Alternative& arg)
            {
                if constexpr (std::is_same_v<Alternative, formalism::ParameterPosition>)
                    result.push_back({ position, arg.value, false });
                else  // formalism::ObjectView
                    result.push_back({ position, arg.index().value, true });
            },
            terms[position]);
    return result;
}

template<typename T>
static details::Rows<T> rows_of(const urd::Sequence<urd::Sequence<T>>& rows)
{ return details::Rows<T>(rows.begin(), rows.end()); }

/// A condition's literals of fact kind T and where a vertex or an edge reads them.
template<formalism::FactKind T>
static details::Literals<T> literals_of(formalism::LiteralListView<LiftedTag, T> literals, size_t arity)
{
    auto result = details::Literals<T> {};
    result.arity = arity;
    auto terms = urd::Sequence<urd::Sequence<details::Term>>();
    auto by_parameter = urd::Sequence<urd::Sequence<ygg::uint_t>>(arity);
    auto by_pair = urd::Sequence<urd::Sequence<ygg::uint_t>>(arity * arity);
    for (const auto literal : literals)
    {
        const auto number = static_cast<ygg::uint_t>(terms.size());
        result.heads.push_back({ literal.atom().predicate().index(), literal.polarity() });
        const auto& element = terms.emplace_back(terms_of(literal.atom().terms()));

        auto has = urd::Sequence<bool>(arity);
        auto constants = false;
        for (const auto& term : element)
        {
            if (term.constant)
                constants = true;
            else
                has[term.value] = true;
        }
        for (size_t p = 0; p < arity; ++p)
        {
            if (has[p])
                by_parameter[p].push_back(number);
            for (size_t q = p + 1; q < arity; ++q)
                if ((has[p] && has[q]) || (constants && (has[p] || has[q])))
                    by_pair[(p * arity) + q].push_back(number);
        }
    }
    result.terms = rows_of(terms);
    result.by_parameter = rows_of(by_parameter);
    result.by_pair = rows_of(by_pair);
    return result;
}

template<formalism::FactKind T>
static details::FunctionTerms<T> function_terms_of(const urd::Sequence<formalism::FunctionTermView<LiftedTag, T>>& fterms)
{
    auto result = details::FunctionTerms<T> {};
    auto terms = urd::Sequence<urd::Sequence<details::Term>>();
    for (const auto fterm : fterms)
    {
        result.number.emplace(fterm.index(), static_cast<ygg::uint_t>(terms.size()));
        result.functions.push_back(fterm.function().index());
        terms.push_back(terms_of(fterm.terms()));
    }
    result.terms = rows_of(terms);
    return result;
}

static auto constraint_terms_of(formalism::RuleBodyView<LiftedTag> element)
{
    auto result = urd::Sequence<details::ConstraintTerms> {};
    for (const auto constraint : element.numeric_constraints())
        result.push_back({ function_terms_of(formalism::collect_fterms<LiftedTag, formalism::StaticTag>(constraint)),
                           function_terms_of(formalism::collect_fterms<LiftedTag, formalism::FluentTag>(constraint)) });
    return result;
}

static details::MutableLiterals literals_of(formalism::RuleBodyView<LiftedTag> element)
{
    auto result = details::MutableLiterals {};
    result.for_each_tag([&](auto kind, auto& literals) { literals = literals_of(element.literals(kind), element.arity()); });
    return result;
}

static auto classify_adjacency(const vefr::kckp::Graph& graph, const formalism::VariableDependencyGraph& dependency_graph)
{
    const auto num_partitions = graph.num_parts();
    assert(num_partitions == dependency_graph.k());
    static_assert(vefr::kckp::AdjacencyKind {} == vefr::kckp::AdjacencyKind::IMPLICIT);
    auto result = vefr::kckp::AdjacencyKinds(urd::row_lengths(num_partitions, num_partitions));
    const auto& dependencies = dependency_graph.binary();

    for (ygg::uint_t pi = 0; pi < num_partitions; ++pi)
        for (ygg::uint_t pj = 0; pj < num_partitions; ++pj)
        {
            if (!dependencies.has_dependency(pi, pj))
                continue;

            result[pi][pj] = dependencies.has_mutable_dependency(pi, pj) ? vefr::kckp::AdjacencyKind::RUNTIME : vefr::kckp::AdjacencyKind::STATIC_ONLY;
        }

    return result;
}

StaticConsistencyGraph::StaticConsistencyGraph(formalism::RuleBodyView<LiftedTag> unary_overapproximation_condition,
                                               formalism::RuleBodyView<LiftedTag> binary_overapproximation_condition,
                                               formalism::RuleBodyView<LiftedTag> hyperedge_condition,
                                               vefr::kckp::Graph compatibility_graph) :
    m_unary_overapproximation_condition(unary_overapproximation_condition),
    m_binary_overapproximation_condition(binary_overapproximation_condition),
    m_unary_overapproximation_vdg(unary_overapproximation_condition),
    m_binary_overapproximation_vdg(binary_overapproximation_condition),
    m_compatibility_graph(std::move(compatibility_graph)),
    m_partitioned_adjacency_layout(m_compatibility_graph, classify_adjacency(m_compatibility_graph, m_binary_overapproximation_vdg)),
    m_unary_overapproximation_literals(literals_of(m_unary_overapproximation_condition)),
    m_binary_overapproximation_literals(literals_of(m_binary_overapproximation_condition)),
    m_hyperedge_literals(literals_of(hyperedge_condition)),
    m_unary_overapproximation_constraints(constraint_terms_of(m_unary_overapproximation_condition)),
    m_binary_overapproximation_constraints(constraint_terms_of(m_binary_overapproximation_condition))
{
}

void StaticConsistencyGraph::initialize_dynamic_consistency_graphs(const AssignmentSets& assignment_sets,
                                                                   vefr::kckp::DeltaGraph& delta_graph,
                                                                   vefr::kckp::FullGraph& full_graph) const
{
    update_vertices(assignment_sets, delta_graph, full_graph);

    const auto num_partitions = m_compatibility_graph.num_parts();
    for (ygg::uint_t pi = 0; pi < num_partitions; ++pi)
        for (ygg::uint_t pj = pi + 1; pj < num_partitions; ++pj)
        {
            if (m_partitioned_adjacency_layout.is_implicit(pi, pj))
                update_implicit_edges(pi, pj, delta_graph, full_graph);
            else if (m_partitioned_adjacency_layout.is_static_only(pi, pj))
                update_static_edges(pi, pj, delta_graph, full_graph);
            else
                update_runtime_edges(pi, pj, assignment_sets, delta_graph, full_graph);
        }
}

details::Vertex StaticConsistencyGraph::vertex_of(ygg::uint_t p, urd::data<vefr::kckp::Vertex> v) const
{ return details::Vertex(formalism::ParameterPosition(p), urd::index<formalism::Object>(m_compatibility_graph.label(v))); }

void StaticConsistencyGraph::update_vertices(const AssignmentSets& assignment_sets,
                                             vefr::kckp::DeltaGraph& delta_graph,
                                             vefr::kckp::FullGraph& full_graph) const
{
    const auto& graph = m_compatibility_graph;
    const auto constraints = m_unary_overapproximation_condition.numeric_constraints();

    for (ygg::uint_t p = 0; p < graph.num_parts(); ++p)
    {
        auto& full_affected_partition = full_graph.affected_partitions[p];
        auto& delta_affected_partition = delta_graph.affected_partitions[p];
        auto& delta_delta_partition = delta_graph.delta_partitions[p];

        if (!m_unary_overapproximation_vdg.unary().has_mutable_dependency(p))
        {
            delta_affected_partition = graph.all(p);
            delta_affected_partition -= full_affected_partition;
            delta_delta_partition = delta_affected_partition;
            full_affected_partition = graph.all(p);
            continue;
        }

        for (const auto v : graph.part(p))
        {
            if (full_affected_partition.contains(v))
                continue;

            const auto vertex = vertex_of(p, v);
            if (details::consistent_literals(vertex, m_unary_overapproximation_literals, assignment_sets)
                && details::consistent_numeric_constraints(vertex, constraints, m_unary_overapproximation_constraints, assignment_sets))
            {
                full_affected_partition.insert(v);
                delta_affected_partition.insert(v);
                delta_delta_partition.insert(v);
            }
        }
    }
}

void StaticConsistencyGraph::update_implicit_edges(ygg::uint_t pi, ygg::uint_t pj, vefr::kckp::DeltaGraph& delta_graph, const vefr::kckp::FullGraph& full_graph)
{
    if (!delta_graph.delta_partitions[pi].empty())
        delta_graph.affected_partitions[pj] |= full_graph.affected_partitions[pj];

    if (!delta_graph.delta_partitions[pj].empty())
        delta_graph.affected_partitions[pi] |= full_graph.affected_partitions[pi];
}

void StaticConsistencyGraph::update_static_edges(ygg::uint_t pi,
                                                 ygg::uint_t pj,
                                                 vefr::kckp::DeltaGraph& delta_graph,
                                                 const vefr::kckp::FullGraph& full_graph) const
{
    const auto& delta_i = delta_graph.delta_partitions[pi];
    const auto& delta_j = delta_graph.delta_partitions[pj];
    const auto target_changed = !delta_j.empty();
    if (!target_changed && delta_i.empty())
        return;

    auto& new_edges = delta_graph.scratch[pj];
    for (const auto vi : target_changed ? full_graph.affected_partitions[pi] : delta_i)
    {
        urd::intersect_neighbours(m_compatibility_graph.rows(), vi, pj, delta_i.contains(vi) ? full_graph.affected_partitions[pj] : delta_j, new_edges);
        if (new_edges.empty())
            continue;
        delta_graph.affected_partitions[pj] |= new_edges;
        delta_graph.affected_partitions[pi].insert(vi);
    }
}

void StaticConsistencyGraph::update_runtime_edges(ygg::uint_t pi,
                                                  ygg::uint_t pj,
                                                  const AssignmentSets& assignment_sets,
                                                  vefr::kckp::DeltaGraph& delta_graph,
                                                  vefr::kckp::FullGraph& full_graph) const
{
    const auto constraints = m_binary_overapproximation_condition.numeric_constraints();
    auto& new_edges = delta_graph.scratch[pj];

    for (const auto vi : full_graph.affected_partitions[pi])
    {
        // The static neighbours of vi among the consistent vertices, without the edges found before.
        urd::intersect_neighbours(m_compatibility_graph.rows(), vi, pj, full_graph.affected_partitions[pj], new_edges);
        new_edges -= full_graph.matrix.runtime_neighbours(vi, pj);

        const auto vertex_i = vertex_of(pi, vi);
        for (const auto vj : new_edges)
        {
            const auto edge = details::Edge(vertex_i, vertex_of(pj, vj));
            if (details::consistent_literals(edge, m_binary_overapproximation_literals, assignment_sets)
                && details::consistent_numeric_constraints(edge, constraints, m_binary_overapproximation_constraints, assignment_sets))
            {
                full_graph.matrix.add_edge(vi, vj);
                delta_graph.matrix.add_edge(vi, vj);
                delta_graph.affected_partitions[pi].insert(vi);
                delta_graph.affected_partitions[pj].insert(vj);
            }
        }
    }
}

const formalism::VariableDependencyGraph& StaticConsistencyGraph::variable_dependeny_graph() const noexcept { return m_binary_overapproximation_vdg; }

const vefr::kckp::Graph& StaticConsistencyGraph::graph() const noexcept { return m_compatibility_graph; }

const vefr::kckp::PartitionedAdjacencyLayout& StaticConsistencyGraph::partitioned_adjacency_layout() const noexcept { return m_partitioned_adjacency_layout; }

const details::MutableLiterals& StaticConsistencyGraph::hyperedge_literals() const noexcept { return m_hyperedge_literals; }

/// The condition with those of its literals and numeric constraints the predicates hold for, over the same variables.
template<typename KeepsLiteral, typename KeepsConstraint>
static std::pair<formalism::RuleBodyView<LiftedTag>, bool> filter_condition(formalism::RuleBodyView<LiftedTag> condition,
                                                                            const KeepsLiteral& keeps_literal,
                                                                            const KeepsConstraint& keeps_constraint,
                                                                            formalism::Builder& builder,
                                                                            formalism::Repository& context)
{
    auto result = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(builder);

    urd::extend(result->variables, condition.variables());
    formalism::append_literals(*result, condition, keeps_literal, builder);
    for (const auto numeric_constraint : condition.numeric_constraints())
        if (keeps_constraint(numeric_constraint))
            urd::append(urd::builder_of(result->numeric_constraints, builder).elements, numeric_constraint);

    return context.insert(*result, builder);
}

std::pair<formalism::RuleBodyView<LiftedTag>, bool> create_overapproximation_conjunctive_condition(size_t k,
                                                                                                   formalism::RuleBodyView<LiftedTag> condition,
                                                                                                   formalism::Builder& builder,
                                                                                                   formalism::Repository& context)
{
    return filter_condition(
        condition,
        [k](const auto& literal) { return literal.polarity() ? kckp_arity(literal) >= k : kckp_arity(literal) == k; },
        [k](const auto& numeric_constraint) { return kckp_arity(numeric_constraint) >= k; },
        builder,
        context);
}

std::pair<formalism::RuleBodyView<LiftedTag>, bool> create_overapproximation_conflicting_conjunctive_condition(size_t k,
                                                                                                               formalism::RuleBodyView<LiftedTag> condition,
                                                                                                               formalism::Builder& builder,
                                                                                                               formalism::Repository& context)
{
    return filter_condition(
        condition,
        // Binary KCKP edges join distinct rule parameters, so a one-parameter literal such as p(x,x) still needs an exact check.
        [k](const auto& literal) { return kckp_arity(literal) > k || (k == 2 && kckp_arity(literal) == 2 && parameter_arity(literal) == 1); },
        [k](const auto& numeric_constraint) { return kckp_arity(numeric_constraint) > k || (k == 2 && kckp_arity(numeric_constraint) == 2); },
        builder,
        context);
}

std::pair<formalism::RuleBodyView<LiftedTag>, bool>
create_hyperedge_conjunctive_condition(formalism::RuleBodyView<LiftedTag> conflicting_condition, formalism::Builder& builder, formalism::Repository& context)
{
    return filter_condition(
        conflicting_condition,
        []<formalism::FactKind F>(formalism::LiteralView<LiftedTag, F> literal) { return !std::same_as<F, formalism::StaticTag> && literal.polarity(); },
        [](const auto& /*numeric_constraint*/) { return false; },
        builder,
        context);
}

std::pair<formalism::RuleBodyView<GroundTag>, bool>
create_ground_nullary_conjunctive_condition(formalism::RuleBodyView<LiftedTag> condition, formalism::Builder& builder, formalism::Repository& context)
{
    auto result = formalism::checkout<formalism::RuleBody<GroundTag>>(builder);
    using ConditionBuilder = std::remove_cvref_t<decltype(*result)>;

    auto binding_empty = urd::Sequence<urd::index<formalism::Object>, urd::flat> {};
    auto grounder_context = formalism::GroundingContext { builder, context, binding_empty };

    formalism::for_each_literal(condition,
                                [&]<formalism::FactKind F>(formalism::LiteralView<LiftedTag, F> literal)
                                {
                                    if (parameter_arity(literal) == 0)
                                        urd::append((*result).*formalism::rule_body_literals_of<ConditionBuilder, F>, ground(literal, grounder_context));
                                });

    for (const auto numeric_constraint : condition.numeric_constraints())
        if (parameter_arity(numeric_constraint) == 0)
            urd::append(result->numeric_constraints, ground(numeric_constraint, grounder_context).first);

    return context.insert(*result, builder);
}
}
