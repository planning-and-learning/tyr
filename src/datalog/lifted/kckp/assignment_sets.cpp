// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/lifted/kckp/assignment_sets.hpp"

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/lifted/kckp/assignment.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/analysis/declarations.hpp"
#include "tyr/formalism/analysis/variable_domain.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <numeric>
#include <optional>
#include <ranges>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <urd/store/shape.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <yggdrasil/core/closed_interval.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{
namespace
{
template<typename Objects, std::invocable<size_t> Emit>
    requires std::ranges::forward_range<const Objects> && std::ranges::sized_range<const Objects>
             && std::same_as<std::ranges::range_value_t<const Objects>, urd::index<formalism::Object>>
             && std::convertible_to<std::ranges::range_reference_t<const Objects>, const urd::index<formalism::Object>&>
void for_each_assignment_rank(const PerfectAssignmentHash& hash, const Objects& objects, urd::Sequence<ygg::uint_t>& numbers, Emit emit)
{
    const auto arity = objects.size();
    assert(numbers.size() == arity);
    auto position = size_t { 0 };
    for (const auto object : objects)
    {
        numbers[position] = hash.number(position, object);
        ++position;
    }

    for (size_t i = 0; i < arity; ++i)
    {
        if (numbers[i] == 0)
            continue;
        emit(hash.rank(i, numbers[i]));
        for (size_t j = i + 1; j < arity; ++j)
            if (numbers[j] != 0)
                emit(hash.rank(i, numbers[i], j, numbers[j]));
    }
}

template<typename T>
bool update_interval(ygg::ClosedInterval<T>& target, const ygg::ClosedInterval<T>& source)
{
    const auto old = target;
    target = hull(target, source);
    return target != old;
}
}

/**
 * PerfectAssignmentHash
 */

PerfectAssignmentHash::PerfectAssignmentHash(const formalism::analysis::VariableDomainList& parameter_domains, size_t num_objects) :
    m_numbers(urd::row_lengths(parameter_domains.size(), num_objects)),
    m_vertex_offsets(parameter_domains.size() + 1, 0),
    m_pair_offsets(urd::row_lengths(parameter_domains.size(), parameter_domains.size()))
{
    const auto num_parameters = parameter_domains.size();

    for (size_t i = 0; i < num_parameters; ++i)
    {
        m_vertex_offsets[i] = m_num_assignments;

        const auto& objects = parameter_domains[i].objects;
        auto number = ygg::uint_t { 0 };
        for (const auto object : objects)
            m_numbers[i][object.value] = ++number;
        m_num_assignments += objects.size();
    }
    m_vertex_offsets[num_parameters] = m_num_assignments;

    for (size_t i = 0; i < num_parameters; ++i)
        for (size_t j = i + 1; j < num_parameters; ++j)
        {
            m_pair_offsets[i][j] = m_num_assignments;
            m_num_assignments += parameter_domains[i].objects.size() * parameter_domains[j].objects.size();
        }
}

ygg::uint_t PerfectAssignmentHash::number(size_t parameter, urd::index<formalism::Object> object) const noexcept
{
    assert(parameter < m_numbers.size() && object.value < m_numbers[parameter].size());
    return m_numbers[parameter][object.value];
}

size_t PerfectAssignmentHash::rank(size_t i, ygg::uint_t number) const noexcept
{
    assert(number != 0);
    return m_vertex_offsets[i] + number - 1;
}

size_t PerfectAssignmentHash::rank(size_t i, ygg::uint_t first_number, size_t j, ygg::uint_t second_number) const noexcept
{
    assert(i < j && first_number != 0 && second_number != 0);
    const auto domain_size = m_vertex_offsets[j + 1] - m_vertex_offsets[j];
    return m_pair_offsets[i][j] + (first_number - 1) * domain_size + second_number - 1;
}

size_t PerfectAssignmentHash::rank(const VertexAssignment& assignment) const noexcept
{
    assert(assignment.is_valid());
    const auto i = assignment.index.value;
    return rank(i, number(i, assignment.object));
}

size_t PerfectAssignmentHash::rank(const EdgeAssignment& assignment) const noexcept
{
    assert(assignment.is_valid());
    const auto i = assignment.first_index.value;
    const auto j = assignment.second_index.value;
    return rank(i, number(i, assignment.first_object), j, number(j, assignment.second_object));
}

std::optional<size_t> PerfectAssignmentHash::find_rank(const VertexAssignment& assignment) const noexcept
{
    assert(assignment.is_valid());
    const auto i = assignment.index.value;
    const auto object = number(i, assignment.object);
    return object == 0 ? std::nullopt : std::optional(rank(i, object));
}

std::optional<size_t> PerfectAssignmentHash::find_rank(const EdgeAssignment& assignment) const noexcept
{
    assert(assignment.is_valid());
    const auto i = assignment.first_index.value;
    const auto j = assignment.second_index.value;
    const auto first = number(i, assignment.first_object);
    const auto second = number(j, assignment.second_object);
    return first == 0 || second == 0 ? std::nullopt : std::optional(rank(i, first, j, second));
}

size_t PerfectAssignmentHash::size() const noexcept { return m_num_assignments; }

/**
 * PredicateAssignmentSet
 */

template<formalism::FactKind T>
PredicateAssignmentSet<T>::PredicateAssignmentSet(formalism::PredicateView<T> predicate,
                                                  const formalism::analysis::VariableDomainList& parameter_domains,
                                                  size_t num_objects) :
    m_predicate_index(predicate.index()),
    m_hash(PerfectAssignmentHash(parameter_domains, num_objects)),
    m_numbers(predicate.arity())
{
}

template<formalism::FactKind T>
void PredicateAssignmentSet<T>::reset() noexcept
{ m_ranks.clear(); }

template<formalism::FactKind T>
void PredicateAssignmentSet<T>::insert(formalism::PredicateRowView<T> binding)
{
    assert(binding.index().template get<formalism::Predicate<T>>() == m_predicate_index);
    for_each_assignment_rank(m_hash, binding.template get<urd::index<formalism::Object>>(), m_numbers, [&](size_t rank) { m_ranks.insert(rank); });
}

template<formalism::FactKind T>
bool PredicateAssignmentSet<T>::operator[](const VertexAssignment& assignment) const noexcept
{
    const auto rank = m_hash.find_rank(assignment);
    return rank && m_ranks.contains(*rank);
}

template<formalism::FactKind T>
bool PredicateAssignmentSet<T>::operator[](const EdgeAssignment& assignment) const noexcept
{
    const auto rank = m_hash.find_rank(assignment);
    return rank && m_ranks.contains(*rank);
}

template<formalism::FactKind T>
bool PredicateAssignmentSet<T>::at(const VertexAssignment& assignment) const noexcept
{ return m_ranks.contains(m_hash.rank(assignment)); }

template<formalism::FactKind T>
bool PredicateAssignmentSet<T>::at(const EdgeAssignment& assignment) const noexcept
{ return m_ranks.contains(m_hash.rank(assignment)); }

template<formalism::FactKind T>
size_t PredicateAssignmentSet<T>::size() const noexcept
{ return m_hash.size(); }

template<formalism::FactKind T>
const PerfectAssignmentHash& PredicateAssignmentSet<T>::hash() const noexcept
{ return m_hash; }

template<formalism::FactKind T>
const urd::Set<size_t, urd::dense, urd::proportional_clear>& PredicateAssignmentSet<T>::set() const noexcept
{ return m_ranks; }

template class PredicateAssignmentSet<formalism::StaticTag>;
template class PredicateAssignmentSet<formalism::FluentTag>;
template class PredicateAssignmentSet<formalism::DerivedTag>;

/**
 * PredicateAssignmentSets
 */

template<formalism::FactKind T>
PredicateAssignmentSets<T>::PredicateAssignmentSets(formalism::PredicateListView<T> predicates,
                                                    const formalism::analysis::PredicateDomainMap<T>& predicate_domains,
                                                    size_t num_objects) :
    m_sets()
{
    /* Validate inputs. */
    for (ygg::uint_t i = 0; i < predicates.size(); ++i)
    {
        assert(predicates[i].index().value == i);
    }

    /* Initialize sets. */
    m_sets.reserve(predicates.size());
    for (const auto predicate : predicates)
        m_sets.emplace_back(PredicateAssignmentSet<T>(predicate, predicate_domains.at(predicate.index()), num_objects));
}

template<formalism::FactKind T>
void PredicateAssignmentSets<T>::reset() noexcept
{
    for (auto& set : m_sets)
        set.reset();
}

template<formalism::FactKind T>
void PredicateAssignmentSets<T>::insert(formalism::AtomView<GroundTag, T> ground_atom)
{ insert(ground_atom.row()); }

template<formalism::FactKind T>
void PredicateAssignmentSets<T>::insert(formalism::PredicateRowView<T> binding)
{ m_sets[binding.index().template get<formalism::Predicate<T>>().value].insert(binding); }

template<formalism::FactKind T>
void PredicateAssignmentSets<T>::insert(formalism::PredicateRowsView<T> bindings)
{
    for (const auto binding : bindings)
        insert(binding);
}

template<formalism::FactKind T>
const PredicateAssignmentSet<T>& PredicateAssignmentSets<T>::set(urd::index<formalism::Predicate<T>> index) const noexcept
{ return m_sets[index.value]; }

template<formalism::FactKind T>
size_t PredicateAssignmentSets<T>::size() const noexcept
{
    return std::accumulate(m_sets.begin(), m_sets.end(), size_t { 0 }, [](auto&& lhs, auto&& rhs) { return lhs + rhs.size(); });
}

template<formalism::FactKind T>
const urd::Sequence<PredicateAssignmentSet<T>>& PredicateAssignmentSets<T>::sets() const noexcept
{ return m_sets; }

template class PredicateAssignmentSets<formalism::StaticTag>;
template class PredicateAssignmentSets<formalism::FluentTag>;
template class PredicateAssignmentSets<formalism::DerivedTag>;

/**
 * FunctionAssignmentSet
 */

template<formalism::FactKind T>
FunctionAssignmentSet<T>::FunctionAssignmentSet(formalism::FunctionView<T> function,
                                                const formalism::analysis::VariableDomainList& parameter_domains,
                                                size_t num_objects) :
    m_function_index(function.index()),
    m_hash(PerfectAssignmentHash(parameter_domains, num_objects)),
    m_set(m_hash.size(), ygg::ClosedInterval<ygg::float_t>()),
    m_numbers(function.arity())
{
}

template<formalism::FactKind T>
void FunctionAssignmentSet<T>::reset() noexcept
{ std::fill(m_set.begin(), m_set.end(), ygg::ClosedInterval<ygg::float_t>()); }

template<formalism::FactKind T>
bool FunctionAssignmentSet<T>::insert(formalism::FunctionRowView<T> binding, const ygg::ClosedInterval<ygg::float_t>& interval)
{
    assert(binding.index().template get<formalism::Function<T>>() == m_function_index);
    auto changed = update_interval(m_set[EmptyAssignment::rank], interval);
    for_each_assignment_rank(m_hash,
                             binding.template get<urd::index<formalism::Object>>(),
                             m_numbers,
                             [&](size_t rank) { changed |= update_interval(m_set[rank], interval); });

    return changed;
}

template<formalism::FactKind T>
bool FunctionAssignmentSet<T>::insert(formalism::FunctionRowView<T> binding, ygg::float_t value)
{ return insert(binding, ygg::ClosedInterval<ygg::float_t>(value, value)); }

template<formalism::FactKind T>
bool FunctionAssignmentSet<T>::insert(formalism::FunctionTermValueView<GroundTag, T> fterm_value)
{ return insert(fterm_value.fterm().row(), fterm_value.value()); }

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> FunctionAssignmentSet<T>::operator[](const EmptyAssignment&) const noexcept
{ return m_set[EmptyAssignment::rank]; }

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> FunctionAssignmentSet<T>::operator[](const VertexAssignment& assignment) const noexcept
{
    const auto rank = m_hash.find_rank(assignment);
    return rank ? m_set[*rank] : ygg::ClosedInterval<ygg::float_t> {};
}

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> FunctionAssignmentSet<T>::operator[](const EdgeAssignment& assignment) const noexcept
{
    const auto rank = m_hash.find_rank(assignment);
    return rank ? m_set[*rank] : ygg::ClosedInterval<ygg::float_t> {};
}

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> FunctionAssignmentSet<T>::at(const EmptyAssignment&) const noexcept
{ return m_set[EmptyAssignment::rank]; }

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> FunctionAssignmentSet<T>::at(const VertexAssignment& assignment) const noexcept
{ return m_set[m_hash.rank(assignment)]; }

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> FunctionAssignmentSet<T>::at(const EdgeAssignment& assignment) const noexcept
{ return m_set[m_hash.rank(assignment)]; }

template<formalism::FactKind T>
size_t FunctionAssignmentSet<T>::size() const noexcept
{ return m_set.size(); }

template<formalism::FactKind T>
const PerfectAssignmentHash& FunctionAssignmentSet<T>::hash() const noexcept
{ return m_hash; }

template class FunctionAssignmentSet<formalism::StaticTag>;
template class FunctionAssignmentSet<formalism::FluentTag>;

/**
 * FunctionAssignmentSets
 */

template<formalism::FactKind T>
FunctionAssignmentSets<T>::FunctionAssignmentSets(formalism::FunctionListView<T> functions,
                                                  const formalism::analysis::FunctionDomainMap<T>& function_domains,
                                                  size_t num_objects) :
    m_sets()
{
    /* Validate inputs. */
    for (ygg::uint_t i = 0; i < functions.size(); ++i)
        assert(functions[i].index().value == i);

    /* Initialize sets. */
    m_sets.reserve(functions.size());
    for (const auto function : functions)
        m_sets.emplace_back(FunctionAssignmentSet<T>(function, function_domains.at(function.index()), num_objects));
}

template<formalism::FactKind T>
void FunctionAssignmentSets<T>::reset() noexcept
{
    for (auto& set : m_sets)
        set.reset();
}

template<formalism::FactKind T>
bool FunctionAssignmentSets<T>::insert(formalism::FunctionRowView<T> binding, const ygg::ClosedInterval<ygg::float_t>& interval)
{ return m_sets[binding.relation().index().value].insert(binding, std::move(interval)); }

template<formalism::FactKind T>
bool FunctionAssignmentSets<T>::insert(formalism::FunctionTermView<GroundTag, T> function_term, ygg::float_t value)
{ return m_sets[function_term.function().index().value].insert(function_term.row(), value); }

template<formalism::FactKind T>
bool FunctionAssignmentSets<T>::insert(formalism::FunctionTermView<GroundTag, T> function_term, const ygg::ClosedInterval<ygg::float_t>& interval)
{ return m_sets[function_term.function().index().value].insert(function_term.row(), std::move(interval)); }

template<formalism::FactKind T>
void FunctionAssignmentSets<T>::insert(formalism::FunctionTermListView<GroundTag, T> function_terms, const urd::Sequence<ygg::float_t>& values)
{
    assert(function_terms.size() == values.size());

    for (size_t i = 0; i < function_terms.size(); ++i)
        insert(function_terms[i], values[i]);
}

template<formalism::FactKind T>
void FunctionAssignmentSets<T>::insert(formalism::FunctionTermValueListView<GroundTag, T> fterm_values)
{
    for (const auto fterm_value : fterm_values)
        insert(fterm_value.fterm(), fterm_value.value());
}

template<formalism::FactKind T>
const FunctionAssignmentSet<T>& FunctionAssignmentSets<T>::set(urd::index<formalism::Function<T>> index) const noexcept
{ return m_sets[index.value]; }

template<formalism::FactKind T>
urd::Sequence<FunctionAssignmentSet<T>>& FunctionAssignmentSets<T>::sets() noexcept
{ return m_sets; }

template<formalism::FactKind T>
const urd::Sequence<FunctionAssignmentSet<T>>& FunctionAssignmentSets<T>::sets() const noexcept
{ return m_sets; }

template<formalism::FactKind T>
size_t FunctionAssignmentSets<T>::size() const noexcept
{
    return std::accumulate(m_sets.begin(), m_sets.end(), size_t { 0 }, [](auto&& lhs, auto&& rhs) { return lhs + rhs.size(); });
}

template class FunctionAssignmentSets<formalism::StaticTag>;
template class FunctionAssignmentSets<formalism::FluentTag>;

/**
 * TaggedAssignmentSets
 */

template<formalism::FactKind T>
TaggedAssignmentSets<T>::TaggedAssignmentSets(formalism::PredicateListView<T> predicates,
                                              formalism::FunctionListView<T> functions,
                                              const formalism::analysis::PredicateDomainMap<T>& predicate_domains,
                                              const formalism::analysis::FunctionDomainMap<T>& function_domains,
                                              size_t num_objects) :
    predicate(predicates, predicate_domains, num_objects),
    function(functions, function_domains, num_objects)
{
}

template<formalism::FactKind T>
TaggedAssignmentSets<T>::TaggedAssignmentSets(formalism::PredicateListView<T> predicates,
                                              formalism::FunctionListView<T> functions,
                                              const formalism::analysis::PredicateDomainMap<T>& predicate_domains,
                                              const formalism::analysis::FunctionDomainMap<T>& function_domains,
                                              size_t num_objects,
                                              const TaggedFactSets<T>& fact_sets) :
    TaggedAssignmentSets(predicates, functions, predicate_domains, function_domains, num_objects)
{ insert(fact_sets); }

template<formalism::FactKind T>
TaggedAssignmentSets<T>::TaggedAssignmentSets(formalism::ProgramView<LiftedTag> program,
                                              const formalism::analysis::ProgramVariableDomains& domains,
                                              const TaggedFactSets<T>& fact_sets) :
    predicate(program.predicates(T {}), formalism::analysis::predicate_domains<T>(domains), program.objects().size()),
    function()
{
    if constexpr (has_function_facts<T>)
        function = FunctionAssignmentSets<T>(program.functions(T {}), formalism::analysis::function_domains<T>(domains), program.objects().size());
    insert(fact_sets);
}

template<formalism::FactKind T>
void TaggedAssignmentSets<T>::insert(const TaggedFactSets<T>& fact_sets)
{
    for (const auto binding : rows(fact_sets))
        predicate.insert(binding);

    if constexpr (has_function_facts<T>)
        for (const auto fact_function : functions(fact_sets))
            for (const auto& [binding, interval] : values(fact_sets, fact_function))
                function.sets()[fact_function.index().value].insert(binding, interval);
}

template<formalism::FactKind T>
void TaggedAssignmentSets<T>::reset() noexcept
{
    predicate.reset();
    if constexpr (has_function_facts<T>)
        function.reset();
}

template struct TaggedAssignmentSets<formalism::StaticTag>;
template struct TaggedAssignmentSets<formalism::FluentTag>;
// Derived facts have no function: only the members that do not build function sets.
template TaggedAssignmentSets<formalism::DerivedTag>::TaggedAssignmentSets(formalism::ProgramView<LiftedTag>,
                                                                           const formalism::analysis::ProgramVariableDomains&,
                                                                           const TaggedFactSets<formalism::DerivedTag>&);
template void TaggedAssignmentSets<formalism::DerivedTag>::insert(const TaggedFactSets<formalism::DerivedTag>&);
template void TaggedAssignmentSets<formalism::DerivedTag>::reset() noexcept;

/**
 * MutableAssignmentSets
 */

MutableAssignmentSets::MutableAssignmentSets(formalism::ProgramView<LiftedTag> program,
                                             const formalism::analysis::ProgramVariableDomains& domains,
                                             const MutableFactSets& fact_sets)
{
    for_each_tag([&]<typename F>(F kind, TaggedAssignmentSets<F>& sets) { sets = TaggedAssignmentSets<F>(program, domains, fact_sets.get(kind)); });
}

void MutableAssignmentSets::reset() noexcept
{
    for_each([](auto& sets) { sets.reset(); });
}

/**
 * AssignmentSets
 */

AssignmentSets::AssignmentSets(const TaggedAssignmentSets<formalism::StaticTag>& static_sets, const MutableAssignmentSets& mutable_sets) :
    m_static_sets(&static_sets),
    m_mutable_sets(&mutable_sets)
{
}

}
