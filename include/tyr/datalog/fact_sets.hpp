// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_FACT_SETS_HPP_
#define TYR_DATALOG_FACT_SETS_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11.hpp>
#include <boost/mp11/algorithm.hpp>
#include <cassert>
#include <concepts>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/ordered_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/repr/values/sparse_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/closed_interval.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace tyr::datalog
{

/// The facts of one predicate: the ids of their rows in the predicate's pool (a bitset that clears only the words it
/// set). Read them as row views with ygg::rows_view(predicate, facts, repository).
template<formalism::FactKind T>
using PredicateFacts = urd::Store<urd::set<urd::index<ygg::Row<formalism::Predicate<T>>>>, urd::dense, urd::proportional_clear>;

/// The facts of one function: the interval of each of its rows, in insertion order.
template<formalism::FactKind T>
using FunctionFacts = urd::Store<urd::map<urd::index<ygg::Row<formalism::Function<T>>>, ygg::ClosedInterval<ygg::float_t>>, urd::dense, urd::insertion_ordered>;

/// Whether the facts of kind T include function values: static and fluent ones do; no function is derived, so the
/// derived facts are those of predicates alone.
template<formalism::FactKind T>
inline constexpr bool has_function_facts = boost::mp11::mp_set_contains<formalism::StaticFluentTags, T>::value;

/// The facts of kind T: those of each predicate and of each function, at its index, and the repository their rows are
/// read through. A kind without function facts (has_function_facts) has no function.
template<formalism::FactKind T>
struct TaggedFactSets
{
    urd::Store<urd::sequence<PredicateFacts<T>>> predicate;
    urd::Store<urd::sequence<FunctionFacts<T>>> function;
    const formalism::Repository* repository = nullptr;

    /// No predicate, no function and no repository yet: a member of MutableFactSets before it is sized.
    TaggedFactSets() = default;

    /// Sized for the predicates (and functions) of kind T of the program, without facts.
    template<TaskKind K>
    TaggedFactSets(formalism::ProgramView<K> program, const formalism::Repository& repository_);

    TaggedFactSets(formalism::PredicateListView<T> predicates, formalism::FunctionListView<T> functions, const formalism::Repository& repository_);

    /// Facts of predicates only (no functions).
    TaggedFactSets(formalism::PredicateListView<T> predicates, const formalism::Repository& repository_) :
        predicate(predicates.size()),
        function(),
        repository(&repository_)
    {
    }

    /// With the atoms and function values given.
    TaggedFactSets(formalism::PredicateListView<T> predicates,
                   formalism::FunctionListView<T> functions,
                   formalism::AtomListView<GroundTag, T> atoms,
                   formalism::FunctionTermValueListView<GroundTag, T> fterm_values,
                   const formalism::Repository& repository_);
};

/// The predicates the facts are sized for, as their indices.
template<formalism::FactKind T>
[[nodiscard]] auto predicate_indices(const TaggedFactSets<T>& facts)
{
    return std::views::iota(ygg::uint_t { 0 }, static_cast<ygg::uint_t>(facts.predicate.size()))
           | std::views::transform([](ygg::uint_t position) { return urd::index<formalism::Predicate<T>>(position); });
}

/// The functions the facts are sized for, as their indices.
template<formalism::FactKind T>
[[nodiscard]] auto function_indices(const TaggedFactSets<T>& facts)
{
    return std::views::iota(ygg::uint_t { 0 }, static_cast<ygg::uint_t>(facts.function.size()))
           | std::views::transform([](ygg::uint_t position) { return urd::index<formalism::Function<T>>(position); });
}

/// The predicates the facts are sized for, as views read through their repository.
template<formalism::FactKind T>
[[nodiscard]] auto predicates(const TaggedFactSets<T>& facts)
{
    return predicate_indices(facts) | std::views::transform([&facts](auto predicate) { return urd::resolve(predicate, *facts.repository); });
}

/// The functions the facts are sized for, as views read through their repository.
template<formalism::FactKind T>
[[nodiscard]] auto functions(const TaggedFactSets<T>& facts)
{
    return function_indices(facts) | std::views::transform([&facts](auto function) { return urd::resolve(function, *facts.repository); });
}

/// The facts of `predicate`, as row views.
template<formalism::FactKind T>
[[nodiscard]] auto rows(const TaggedFactSets<T>& facts, formalism::PredicateView<T> predicate)
{ return ygg::rows_view(predicate.index(), facts.predicate[predicate.index().value], *facts.repository); }

/// The facts of every predicate, as row views, predicate by predicate.
template<formalism::FactKind T>
[[nodiscard]] auto rows(const TaggedFactSets<T>& facts)
{
    return predicate_indices(facts)
           | std::views::transform([&facts](auto predicate) { return ygg::rows_view(predicate, facts.predicate[predicate.value], *facts.repository); })
           | std::views::join;
}

/// The values of `function`: each fact as its row view with its interval, in insertion order.
template<formalism::FactKind T>
[[nodiscard]] auto values(const TaggedFactSets<T>& facts, formalism::FunctionView<T> function)
{
    return facts.function[function.index().value]
           | std::views::transform(
               [&facts, function = function.index()](const auto& entry)
               {
                   const auto& [id, interval] = entry;
                   return std::pair(facts.repository->view(formalism::FunctionRowKey<T> { function, id }), interval);
               });
}

/// Adds the fact; whether it is new.
template<formalism::FactKind T>
bool insert(TaggedFactSets<T>& facts, formalism::PredicateRowKey<T> fact)
{ return facts.predicate[fact.template get<formalism::Predicate<T>>().value].insert(fact.template get<ygg::Row<formalism::Predicate<T>>>()).second; }

/// Adds a fact stored in a layer the fact sets' repository sees (its key names the same row there); whether it is new.
template<formalism::FactKind T>
bool insert(TaggedFactSets<T>& facts, formalism::PredicateRowView<T> fact)
{
    if (!facts.repository->sees(fact.context()))
        throw std::invalid_argument("tyr::datalog::insert: the fact is stored in a layer the fact sets' repository does not see");
    return insert(facts, fact.index());
}

template<formalism::FactKind T>
[[nodiscard]] bool contains(const TaggedFactSets<T>& facts, formalism::PredicateRowKey<T> fact)
{ return facts.predicate[fact.template get<formalism::Predicate<T>>().value].contains(fact.template get<ygg::Row<formalism::Predicate<T>>>()); }

/// Widens the fact's interval by `interval` (its hull), adding it where it has none; whether the interval changed.
template<formalism::FactKind T>
bool insert(TaggedFactSets<T>& facts, formalism::FunctionRowKey<T> fact, const ygg::ClosedInterval<ygg::float_t>& interval)
{
    auto& values = facts.function[fact.template get<formalism::Function<T>>().value];
    const auto [it, inserted] = values.try_emplace(fact.template get<ygg::Row<formalism::Function<T>>>(), interval);
    if (inserted)
        return true;
    auto& held = values.at(fact.template get<ygg::Row<formalism::Function<T>>>());
    const auto widened = hull(held, interval);
    if (widened == held)
        return false;
    held = widened;
    return true;
}

/// insert of a function fact stored as insert's: widens its interval by `interval`; whether the interval changed.
template<formalism::FactKind T>
bool insert(TaggedFactSets<T>& facts, formalism::FunctionRowView<T> fact, const ygg::ClosedInterval<ygg::float_t>& interval)
{
    if (!facts.repository->sees(fact.context()))
        throw std::invalid_argument("tyr::datalog::insert: the fact is stored in a layer the fact sets' repository does not see");
    return insert(facts, fact.index(), interval);
}

/// The fact's interval; empty where it has none.
template<formalism::FactKind T>
[[nodiscard]] ygg::ClosedInterval<ygg::float_t> value(const TaggedFactSets<T>& facts, formalism::FunctionRowKey<T> fact)
{
    const auto& values = facts.function[fact.template get<formalism::Function<T>>().value];
    return values.contains(fact.template get<ygg::Row<formalism::Function<T>>>()) ? values.at(fact.template get<ygg::Row<formalism::Function<T>>>()) :
                                                                                    ygg::ClosedInterval<ygg::float_t>();
}

/// Adds the facts of `other`; whether any fact or interval changed.
template<formalism::FactKind T>
bool insert(TaggedFactSets<T>& facts, const TaggedFactSets<T>& other)
{
    auto changed = false;
    for (ygg::uint_t i = 0; i < other.predicate.size(); ++i)
        for (const auto row : other.predicate[i])
            changed |= facts.predicate[i].insert(row).second;
    for (ygg::uint_t i = 0; i < other.function.size(); ++i)
        for (const auto& [row, interval] : other.function[i])
            changed |= insert(facts, formalism::FunctionRowKey<T> { urd::index<formalism::Function<T>>(i), row }, interval);
    return changed;
}

/// Removes every fact, keeping storage.
template<formalism::FactKind T>
void clear(TaggedFactSets<T>& facts) noexcept
{
    for (auto& rows : facts.predicate)
        rows.clear();
    for (auto& values : facts.function)
        values.clear();
}

template<formalism::FactKind T>
TaggedFactSets<T>::TaggedFactSets(formalism::PredicateListView<T> predicates,
                                  formalism::FunctionListView<T> functions,
                                  const formalism::Repository& repository_) :
    predicate(predicates.size()),
    function(functions.size()),
    repository(&repository_)
{
    for (ygg::uint_t i = 0; i < predicates.size(); ++i)
        assert(predicates[i].index().value == i);
    for (ygg::uint_t i = 0; i < functions.size(); ++i)
        assert(functions[i].index().value == i);
}

template<formalism::FactKind T>
template<TaskKind K>
TaggedFactSets<T>::TaggedFactSets(formalism::ProgramView<K> program, const formalism::Repository& repository_) :
    predicate(program.template predicates<T>().size()),
    function(),
    repository(&repository_)
{
    if constexpr (has_function_facts<T>)
        function.resize(program.template functions<T>().size());
}

/// Adds the program's facts of kind T: its atoms, and its function values where the kind has them.
template<formalism::FactKind T, TaskKind K>
void insert_program_facts(TaggedFactSets<T>& facts, formalism::ProgramView<K> program)
{
    for (const auto atom : program.template atoms<T>())
        insert(facts, atom.row().index());
    if constexpr (has_function_facts<T>)
        for (const auto fterm_value : program.template fterm_values<T>())
            insert(facts, fterm_value.fterm().row().index(), ygg::ClosedInterval<ygg::float_t>(fterm_value.value(), fterm_value.value()));
}

template<formalism::FactKind T>
TaggedFactSets<T>::TaggedFactSets(formalism::PredicateListView<T> predicates,
                                  formalism::FunctionListView<T> functions,
                                  formalism::AtomListView<GroundTag, T> atoms,
                                  formalism::FunctionTermValueListView<GroundTag, T> fterm_values,
                                  const formalism::Repository& repository_) :
    TaggedFactSets(predicates, functions, repository_)
{
    for (const auto atom : atoms)
        insert(*this, atom.row().index());
    for (const auto fterm_value : fterm_values)
        insert(*this, fterm_value.fterm().row().index(), ygg::ClosedInterval<ygg::float_t>(fterm_value.value(), fterm_value.value()));
}

template<typename F>
using MutableTaggedFactSets = TaggedFactSets<F>;

/// The facts of each mutable kind (MutableTags), each reached by get<F>(): the facts that evaluation derives.
class MutableFactSets : public MutableFamily<MutableTaggedFactSets>
{
public:
    MutableFactSets() = default;

    /// Sized for the predicates (and functions) of each mutable kind of the program, without facts.
    template<TaskKind K>
    MutableFactSets(formalism::ProgramView<K> program, const formalism::Repository& repository)
    {
        boost::mp11::mp_for_each<MutableTags>([&]<typename F>(F) { this->template get<F>() = TaggedFactSets<F>(program, repository); });
    }
};

/// Adds the fact; whether it is new.
template<formalism::FactKind F>
bool insert(MutableFactSets& facts, formalism::PredicateRowKey<F> fact)
{ return insert(facts.template get<F>(), fact); }

template<formalism::FactKind F>
bool insert(MutableFactSets& facts, formalism::PredicateRowView<F> fact)
{ return insert(facts.template get<F>(), fact); }

template<formalism::FactKind F>
[[nodiscard]] bool contains(const MutableFactSets& facts, formalism::PredicateRowKey<F> fact)
{ return contains(facts.template get<F>(), fact); }

/// Adds the program's facts of each mutable kind.
template<TaskKind K>
void insert_program_facts(MutableFactSets& facts, formalism::ProgramView<K> program)
{
    boost::mp11::mp_for_each<MutableTags>([&]<typename F>(F) { insert_program_facts(facts.template get<F>(), program); });
}

/// Adds the facts of `other`; whether any fact or interval changed.
inline bool insert(MutableFactSets& facts, const MutableFactSets& other)
{
    auto changed = false;
    boost::mp11::mp_for_each<MutableTags>([&]<typename F>(F) { changed |= insert(facts.template get<F>(), other.template get<F>()); });
    return changed;
}

/// Removes every fact, keeping storage.
inline void clear(MutableFactSets& facts) noexcept
{
    boost::mp11::mp_for_each<MutableTags>([&]<typename F>(F) { clear(facts.template get<F>()); });
}

/// The facts of every kind: the static ones and those of each mutable kind.
class FactSets
{
public:
    FactSets(const TaggedFactSets<formalism::StaticTag>& static_sets, const MutableFactSets& mutable_sets) noexcept :
        m_static_sets(&static_sets),
        m_mutable_sets(&mutable_sets)
    {
    }

    template<formalism::FactKind T>
    [[nodiscard]] const TaggedFactSets<T>& get() const noexcept
    {
        if constexpr (std::same_as<T, formalism::StaticTag>)
            return *m_static_sets;
        else
            return m_mutable_sets->template get<T>();
    }

private:
    const TaggedFactSets<formalism::StaticTag>* m_static_sets;
    const MutableFactSets* m_mutable_sets;
};

}

#endif
