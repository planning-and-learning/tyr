// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_ASSIGNMENT_SETS_HPP_
#define TYR_DATALOG_ASSIGNMENT_SETS_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/lifted/kckp/assignment.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/analysis/declarations.hpp"
#include "tyr/formalism/analysis/variable_domain.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/datalog/analysis/variable_domains.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <cassert>
#include <concepts>
#include <cstddef>
#include <optional>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/jagged.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <yggdrasil/core/closed_interval.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{

/// Ranks the assignments of a relation's parameters: first the empty one, then those of one parameter, then of two.
class PerfectAssignmentHash
{
public:
    PerfectAssignmentHash(const formalism::analysis::VariableDomainList& parameter_domains, size_t num_objects);

    /// The object's number in the parameter's domain, from 1; 0 if the domain lacks it.
    [[nodiscard]] ygg::uint_t number(size_t parameter, urd::index<formalism::Object> object) const noexcept;

    /// The rank of the assignment of the object numbered `number` to parameter i, and of two to parameters i < j.
    [[nodiscard]] size_t rank(size_t i, ygg::uint_t number) const noexcept;
    [[nodiscard]] size_t rank(size_t i, ygg::uint_t first_number, size_t j, ygg::uint_t second_number) const noexcept;

    [[nodiscard]] size_t rank(const VertexAssignment& assignment) const noexcept;
    [[nodiscard]] size_t rank(const EdgeAssignment& assignment) const noexcept;
    [[nodiscard]] std::optional<size_t> find_rank(const VertexAssignment& assignment) const noexcept;
    [[nodiscard]] std::optional<size_t> find_rank(const EdgeAssignment& assignment) const noexcept;

    [[nodiscard]] size_t size() const noexcept;

private:
    size_t m_num_assignments = 1;
    urd::Sequence<urd::Sequence<ygg::uint_t>, urd::fixed_shape> m_numbers;  ///< per parameter and object
    urd::Sequence<size_t> m_vertex_offsets;
    urd::Sequence<urd::Sequence<size_t>, urd::fixed_shape> m_pair_offsets;
};

template<formalism::FactKind T>
class PredicateAssignmentSet
{
private:
    urd::index<formalism::Predicate<T>> m_predicate_index;

    PerfectAssignmentHash m_hash;
    /// The ranks of the assignments held: a bitset that clears only the words it set.
    urd::Set<size_t, urd::dense, urd::proportional_clear> m_ranks;
    urd::Sequence<ygg::uint_t> m_numbers;  ///< of the objects of the row inserted

public:
    PredicateAssignmentSet(formalism::PredicateView<T> predicate, const formalism::analysis::VariableDomainList& parameter_domains, size_t num_objects);

    void reset() noexcept;

    void insert(formalism::PredicateRowView<T> binding);

    bool operator[](const VertexAssignment& assignment) const noexcept;
    bool operator[](const EdgeAssignment& assignment) const noexcept;
    [[nodiscard]] bool at(const VertexAssignment& assignment) const noexcept;
    [[nodiscard]] bool at(const EdgeAssignment& assignment) const noexcept;

    [[nodiscard]] size_t size() const noexcept;
    [[nodiscard]] const PerfectAssignmentHash& hash() const noexcept;
    [[nodiscard]] const urd::Set<size_t, urd::dense, urd::proportional_clear>& set() const noexcept;
};

template<formalism::FactKind T>
class PredicateAssignmentSets
{
private:
    urd::Sequence<PredicateAssignmentSet<T>> m_sets;

public:
    PredicateAssignmentSets() = default;

    PredicateAssignmentSets(formalism::PredicateListView<T> predicates,
                            const formalism::analysis::PredicateDomainMap<T>& predicate_domains,
                            size_t num_objects);

    void reset() noexcept;

    void insert(formalism::AtomView<GroundTag, T> ground_atom);
    void insert(formalism::PredicateRowView<T> binding);
    void insert(formalism::PredicateRowsView<T> bindings);

    [[nodiscard]] const PredicateAssignmentSet<T>& set(urd::index<formalism::Predicate<T>> index) const noexcept;

    [[nodiscard]] size_t size() const noexcept;

    [[nodiscard]] const urd::Sequence<PredicateAssignmentSet<T>>& sets() const noexcept;
};

template<formalism::FactKind T>
class FunctionAssignmentSet
{
private:
    urd::index<formalism::Function<T>> m_function_index;

    PerfectAssignmentHash m_hash;
    urd::Sequence<ygg::ClosedInterval<ygg::float_t>> m_set;
    urd::Sequence<ygg::uint_t> m_numbers;  ///< of the objects of the row inserted

public:
    FunctionAssignmentSet(formalism::FunctionView<T> function, const formalism::analysis::VariableDomainList& parameter_domains, size_t num_objects);

    void reset() noexcept;

    bool insert(formalism::FunctionRowView<T> binding, const ygg::ClosedInterval<ygg::float_t>& interval);
    bool insert(formalism::FunctionRowView<T> binding, ygg::float_t value);
    bool insert(formalism::FunctionTermValueView<GroundTag, T> fterm_value);

    ygg::ClosedInterval<ygg::float_t> operator[](const EmptyAssignment& assignment) const noexcept;
    ygg::ClosedInterval<ygg::float_t> operator[](const VertexAssignment& assignment) const noexcept;
    ygg::ClosedInterval<ygg::float_t> operator[](const EdgeAssignment& assignment) const noexcept;

    [[nodiscard]] ygg::ClosedInterval<ygg::float_t> at(const EmptyAssignment& assignment) const noexcept;
    [[nodiscard]] ygg::ClosedInterval<ygg::float_t> at(const VertexAssignment& assignment) const noexcept;
    [[nodiscard]] ygg::ClosedInterval<ygg::float_t> at(const EdgeAssignment& assignment) const noexcept;

    [[nodiscard]] size_t size() const noexcept;
    [[nodiscard]] const PerfectAssignmentHash& hash() const noexcept;
};

template<formalism::FactKind T>
class FunctionAssignmentSets
{
private:
    urd::Sequence<FunctionAssignmentSet<T>> m_sets;

public:
    /// No function: those of a kind without function facts (has_function_facts).
    FunctionAssignmentSets() = default;

    FunctionAssignmentSets(formalism::FunctionListView<T> functions, const formalism::analysis::FunctionDomainMap<T>& function_domains, size_t num_objects);

    void reset() noexcept;

    bool insert(formalism::FunctionRowView<T> binding, const ygg::ClosedInterval<ygg::float_t>& interval);
    bool insert(formalism::FunctionTermView<GroundTag, T> function_term, ygg::float_t value);
    bool insert(formalism::FunctionTermView<GroundTag, T> function_term, const ygg::ClosedInterval<ygg::float_t>& interval);
    void insert(formalism::FunctionTermListView<GroundTag, T> function_terms, const urd::Sequence<ygg::float_t>& values);
    void insert(formalism::FunctionTermValueListView<GroundTag, T> fterm_values);

    [[nodiscard]] const FunctionAssignmentSet<T>& set(urd::index<formalism::Function<T>> index) const noexcept;
    urd::Sequence<FunctionAssignmentSet<T>>& sets() noexcept;
    [[nodiscard]] const urd::Sequence<FunctionAssignmentSet<T>>& sets() const noexcept;

    [[nodiscard]] size_t size() const noexcept;
};

/// The assignment sets of the facts of kind T: of its predicates, and of its functions where the kind has function facts
/// (has_function_facts; none for derived facts).
template<formalism::FactKind T>
struct TaggedAssignmentSets
{
    PredicateAssignmentSets<T> predicate;
    FunctionAssignmentSets<T> function;

    /// No set yet: a member of MutableAssignmentSets before it is built.
    TaggedAssignmentSets() = default;

    /// The sets of the program's predicates (and functions) of kind T over their domains, holding `fact_sets`.
    TaggedAssignmentSets(formalism::ProgramView<LiftedTag> program,
                         const formalism::analysis::ProgramVariableDomains& domains,
                         const TaggedFactSets<T>& fact_sets);

    TaggedAssignmentSets(formalism::PredicateListView<T> predicates,
                         formalism::FunctionListView<T> functions,
                         const formalism::analysis::PredicateDomainMap<T>& predicate_domains,
                         const formalism::analysis::FunctionDomainMap<T>& function_domains,
                         size_t num_objects);
    TaggedAssignmentSets(formalism::PredicateListView<T> predicates,
                         formalism::FunctionListView<T> functions,
                         const formalism::analysis::PredicateDomainMap<T>& predicate_domains,
                         const formalism::analysis::FunctionDomainMap<T>& function_domains,
                         size_t num_objects,
                         const TaggedFactSets<T>& fact_sets);

    void insert(const TaggedFactSets<T>& fact_sets);

    void reset() noexcept;
};

template<typename F>
using MutableTaggedAssignmentSets = TaggedAssignmentSets<F>;

/// The assignment sets of each mutable kind (MutableTags), each reached by get(F {}).
class MutableAssignmentSets : public MutableFamily<MutableTaggedAssignmentSets>
{
public:
    MutableAssignmentSets() = default;

    /// The sets of the program's predicates (and functions) of each mutable kind, holding `fact_sets`.
    MutableAssignmentSets(formalism::ProgramView<LiftedTag> program,
                          const formalism::analysis::ProgramVariableDomains& domains,
                          const MutableFactSets& fact_sets);

    /// Inserts the fact of kind F.
    template<formalism::FactKind F>
    void insert(formalism::PredicateRowView<F> binding)
    { this->get(F {}).predicate.insert(binding); }

    void reset() noexcept;
};

/// The assignment sets of every kind: the static ones and those of each mutable kind.
class AssignmentSets
{
public:
    AssignmentSets(const TaggedAssignmentSets<formalism::StaticTag>& static_sets, const MutableAssignmentSets& mutable_sets);

    template<formalism::FactKind T>
    [[nodiscard]] const TaggedAssignmentSets<T>& get(T /*kind*/) const noexcept
    {
        if constexpr (std::same_as<T, formalism::StaticTag>)
            return *m_static_sets;
        else
            return m_mutable_sets->get(T {});
    }

private:
    const TaggedAssignmentSets<formalism::StaticTag>* m_static_sets;
    const MutableAssignmentSets* m_mutable_sets;
};

}

#endif
