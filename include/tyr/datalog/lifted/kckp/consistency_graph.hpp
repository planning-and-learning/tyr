// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_CONSISTENCY_GRAPH_HPP_
#define TYR_DATALOG_CONSISTENCY_GRAPH_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/lifted/kckp/assignment_sets.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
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
#include "tyr/formalism/variable_dependency_graph.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <cstddef>
#include <fmt/base.h>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <vector>
#include <vefr/kckp/delta_kckp.hpp>
#include <vefr/kckp/kckp.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::datalog
{
class StaticConsistencyGraph;

namespace details
{
/**
 * What a rule's condition checks against the assignment sets
 *
 * Fluent assignment sets are rebuilt once per state and shared across rules. A rule keeps, per element of its condition
 * (a literal's atom or a function term), the element's terms, and its literals filed by the parameters they have, so
 * that a vertex or an edge of the consistency graph reads the assignments it makes from the shared sets.
 */

/// A term of an element: its position, and what is there, a rule parameter or a constant.
struct Term
{
    ygg::uint_t position = 0;
    ygg::uint_t value = 0;  ///< the parameter's index, or the constant's object index
    bool constant = false;

    friend bool operator==(const Term&, const Term&) = default;
};

/// Per element its terms, in position order; or per filing key its element numbers: rows stored compressed.
template<typename T>
using Rows = urd::Sequence<urd::Sequence<T, urd::frozen>>;

template<formalism::FactKind T>
struct LiteralHead
{
    urd::index<formalism::Predicate<T>> predicate;
    bool polarity = false;
};

/// A condition's literals of fact kind T, numbered in its literal order, and filed by their parameters: a vertex of
/// parameter p reads the literals at by_parameter[p]; an edge of p < q those at by_pair[p * arity + q], the literals
/// with p and q, or with p or q and a constant.
template<formalism::FactKind T>
struct Literals
{
    urd::Sequence<LiteralHead<T>> heads;
    Rows<Term> terms;
    Rows<ygg::uint_t> by_parameter;
    Rows<ygg::uint_t> by_pair;
    size_t arity = 0;
};

template<typename F>
using LiteralsOf = Literals<F>;

/// A condition's literals of each mutable fact kind (MutableTags), each reached by get(F {}).
using MutableLiterals = MutableFamily<LiteralsOf>;

/// A numeric constraint's function terms of fact kind T: its terms and function, by the function term.
template<formalism::FactKind T>
struct FunctionTerms
{
    urd::Map<urd::index<formalism::FunctionTerm<LiftedTag, T>>, ygg::uint_t> number;
    urd::Sequence<urd::index<formalism::Function<T>>> functions;
    Rows<Term> terms;
};

struct ConstraintTerms
{
    FunctionTerms<formalism::StaticTag> static_terms;
    FunctionTerms<formalism::FluentTag> fluent_terms;
};

/**
 * Vertex
 */

/// @brief A vertex [parameter_position/object_index] in the consistency graph.
class Vertex
{
private:
    formalism::ParameterPosition m_parameter_position;
    urd::index<formalism::Object> m_object_index;

public:
    Vertex(formalism::ParameterPosition parameter_position, urd::index<formalism::Object> object_index) noexcept :
        m_parameter_position(parameter_position),
        m_object_index(object_index)
    {
    }

    [[nodiscard]] auto parameter_position() const noexcept { return m_parameter_position; }

    [[nodiscard]] auto object_index() const noexcept { return m_object_index; }

    static constexpr std::string_view name = "Vertex";

    using fields = urd::Fields<urd::field<"parameter_position", &Vertex::m_parameter_position>, urd::field<"object_index", &Vertex::m_object_index>>;
};

/**
 * Edge
 */

class Edge
{
private:
    Vertex m_vi;
    Vertex m_vj;

public:
    Edge(Vertex vi, Vertex vj) noexcept : m_vi(vi), m_vj(vj) {}

    [[nodiscard]] const auto& vi() const noexcept { return m_vi; }

    [[nodiscard]] const auto& vj() const noexcept { return m_vj; }

    static constexpr std::string_view name = "Edge";

    using fields = urd::Fields<urd::field<"vi", &Edge::m_vi>, urd::field<"vj", &Edge::m_vj>>;
};

}

class StaticConsistencyGraph
{
public:
    StaticConsistencyGraph(formalism::RuleBodyView<LiftedTag> unary_overapproximation_condition,
                           formalism::RuleBodyView<LiftedTag> binary_overapproximation_condition,
                           formalism::RuleBodyView<LiftedTag> hyperedge_condition,
                           vefr::kckp::Graph compatibility_graph);

    void
    initialize_dynamic_consistency_graphs(const AssignmentSets& assignment_sets, vefr::kckp::DeltaGraph& delta_graph, vefr::kckp::FullGraph& full_graph) const;

    [[nodiscard]] const formalism::VariableDependencyGraph& variable_dependeny_graph() const noexcept;
    [[nodiscard]] const vefr::kckp::Graph& graph() const noexcept;
    [[nodiscard]] const vefr::kckp::PartitionedAdjacencyLayout& partitioned_adjacency_layout() const noexcept;
    /// The hyperedge condition's literals of each mutable kind, in its literal order.
    [[nodiscard]] const details::MutableLiterals& hyperedge_literals() const noexcept;

private:
    [[nodiscard]] details::Vertex vertex_of(ygg::uint_t p, urd::data<vefr::kckp::Vertex> v) const;

    /// Adds the vertices that became consistent to both graphs.
    void update_vertices(const AssignmentSets& assignment_sets, vefr::kckp::DeltaGraph& delta_graph, vefr::kckp::FullGraph& full_graph) const;

    /// One per AdjacencyKind: marks the vertices of parts pi and pj with a new edge between the parts in the delta graph.
    static void update_implicit_edges(ygg::uint_t pi, ygg::uint_t pj, vefr::kckp::DeltaGraph& delta_graph, const vefr::kckp::FullGraph& full_graph);
    void update_static_edges(ygg::uint_t pi, ygg::uint_t pj, vefr::kckp::DeltaGraph& delta_graph, const vefr::kckp::FullGraph& full_graph) const;
    /// Also adds the edges that became consistent to both graphs.
    void update_runtime_edges(ygg::uint_t pi,
                              ygg::uint_t pj,
                              const AssignmentSets& assignment_sets,
                              vefr::kckp::DeltaGraph& delta_graph,
                              vefr::kckp::FullGraph& full_graph) const;

    formalism::RuleBodyView<LiftedTag> m_unary_overapproximation_condition;
    formalism::RuleBodyView<LiftedTag> m_binary_overapproximation_condition;

    formalism::VariableDependencyGraph m_unary_overapproximation_vdg;
    formalism::VariableDependencyGraph m_binary_overapproximation_vdg;

    vefr::kckp::Graph m_compatibility_graph;
    vefr::kckp::PartitionedAdjacencyLayout m_partitioned_adjacency_layout;

    details::MutableLiterals m_unary_overapproximation_literals;
    details::MutableLiterals m_binary_overapproximation_literals;
    details::MutableLiterals m_hyperedge_literals;

    urd::Sequence<details::ConstraintTerms> m_unary_overapproximation_constraints;
    urd::Sequence<details::ConstraintTerms> m_binary_overapproximation_constraints;
};

extern std::pair<formalism::RuleBodyView<GroundTag>, bool>
create_ground_nullary_conjunctive_condition(formalism::RuleBodyView<LiftedTag> condition, formalism::Builder& builder, formalism::Repository& context);

extern std::pair<formalism::RuleBodyView<LiftedTag>, bool> create_overapproximation_conjunctive_condition(size_t k,
                                                                                                          formalism::RuleBodyView<LiftedTag> condition,
                                                                                                          formalism::Builder& builder,
                                                                                                          formalism::Repository& context);

extern std::pair<formalism::RuleBodyView<LiftedTag>, bool>
create_overapproximation_conflicting_conjunctive_condition(size_t k,
                                                           formalism::RuleBodyView<LiftedTag> condition,
                                                           formalism::Builder& builder,
                                                           formalism::Repository& context);

/// The positive fluent and derived literals of the conflicting condition: a new atom of one anchors the cliques it makes
/// applicable.
extern std::pair<formalism::RuleBodyView<LiftedTag>, bool>
create_hyperedge_conjunctive_condition(formalism::RuleBodyView<LiftedTag> conflicting_condition, formalism::Builder& builder, formalism::Repository& context);

}

template<>
struct fmt::formatter<tyr::datalog::StaticConsistencyGraph, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::datalog::StaticConsistencyGraph&, fmt::format_context& ctx) const;
};

#endif
