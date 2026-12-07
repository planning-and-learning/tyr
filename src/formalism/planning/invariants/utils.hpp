// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_FORMALISM_PLANNING_INVARIANTS_UTILS_HPP_
#define TYR_SRC_FORMALISM_PLANNING_INVARIANTS_UTILS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/invariant_builder.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unification/structure_traits_impl.hpp"
#include "tyr/formalism/unification/term_operations.hpp"

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <urd/elements/child.hpp>
#include <urd/elements/clone.hpp>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/less.hpp>
#include <urd/elements/pack.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>

namespace tyr::formalism::invariant
{

/// A lifted atom of kind F as invariant synthesis works on it: its builder, whose children (its parameters, its
/// predicate, its terms' objects) hold the keys of records interned in the domain's repository.
template<FactKind F>
using AtomBuilder = urd::builder<Atom<LiftedTag, F>, Repository>;

/// A term of an atom's builder: an object's child, or a parameter.
using TermBuilder = std::ranges::range_value_t<decltype(AtomBuilder<FluentTag>::terms)>;

/// The term a builder's term names: its object's key, or its parameter.
inline Term term_of(const TermBuilder& term)
{
    if (const auto* parameter = std::get_if<ParameterPosition>(&term))
        return Term(*parameter);
    else
        return Term(std::get<urd::index<Object>>(std::get<urd::child<Object, Repository>>(term)));
}

/// The builder's term of a term.
inline TermBuilder term_builder(const Term& term)
{
    if (unification::is_parameter(term))
        return TermBuilder(unification::parameter(term));
    else
        return TermBuilder(urd::child<Object, Repository>(unification::object(term)));
}

/// The key of an atom's predicate.
template<FactKind F>
urd::index<Predicate<F>> predicate_of(const AtomBuilder<F>& atom)
{ return std::get<urd::index<Predicate<F>>>(atom.predicate); }

/// The builder of an interned atom: its children its record's keys.
template<FactKind F>
AtomBuilder<F> atom_builder(AtomView<LiftedTag, F> atom)
{
    auto result = AtomBuilder<F>();
    urd::build_from(atom, result);
    return result;
}

/// What synthesis builds candidates with: the repository their predicates and objects are read through, and the pool
/// of their atoms' builders (a candidate's atoms are built children until it is interned). It outlives every
/// candidate, and stays where it is.
struct CandidateStorage
{
    const Repository* repository = nullptr;
    urd::Store<urd::slots<AtomBuilder<FluentTag>>> atoms;
};

/// An atom of a candidate: the builder its child holds (a candidate's atoms are always built).
inline const AtomBuilder<FluentTag>& atom_of(const urd::child<Atom<LiftedTag, FluentTag>, Repository>& part) { return urd::built(part); }

inline AtomBuilder<FluentTag>& atom_of(urd::child<Atom<LiftedTag, FluentTag>, Repository>& part) { return urd::built(part); }

/// Its atoms sorted and without duplicates: the canonical form candidates are compared in.
inline void canonicalize(urd::builder<Invariant, Repository>& inv)
{
    const auto less = urd::Less<AtomBuilder<FluentTag>> {};
    const auto equal = urd::EqualTo<AtomBuilder<FluentTag>> {};
    std::ranges::sort(inv.atoms, [&](const auto& lhs, const auto& rhs) { return less(atom_of(lhs), atom_of(rhs)); });
    const auto [first, last] = std::ranges::unique(inv.atoms, [&](const auto& lhs, const auto& rhs) { return equal(atom_of(lhs), atom_of(rhs)); });
    inv.atoms.erase(first, last);
}

/// A candidate of these atoms, each built in a slot of `storage`, canonical.
inline urd::builder<Invariant, Repository> make_candidate(std::size_t num_rigid_variables,
                                                          std::size_t num_counted_variables,
                                                          urd::Store<urd::sequence<AtomBuilder<FluentTag>>> atoms,
                                                          CandidateStorage& storage)
{
    auto result = urd::builder<Invariant, Repository>();
    result.num_rigid_variables = static_cast<ygg::uint_t>(num_rigid_variables);
    result.num_counted_variables = static_cast<ygg::uint_t>(num_counted_variables);
    for (auto& atom : atoms)
        urd::builder_of(result.atoms.emplace_back(), storage.atoms) = std::move(atom);
    canonicalize(result);
    return result;
}

/// Whether some atom of the candidate has this predicate.
inline bool has_predicate(const urd::builder<Invariant, Repository>& inv, urd::index<Predicate<FluentTag>> predicate)
{
    return std::ranges::any_of(inv.atoms, [&](const auto& part) { return predicate_of(atom_of(part)) == predicate; });
}

/// The candidate's atom of this predicate, if any (an invariant's atoms have distinct predicates).
inline const AtomBuilder<FluentTag>* find_part(const urd::builder<Invariant, Repository>& inv, urd::index<Predicate<FluentTag>> predicate)
{
    const auto it = std::ranges::find_if(inv.atoms, [&](const auto& part) { return predicate_of(atom_of(part)) == predicate; });
    return (it == inv.atoms.end()) ? nullptr : &atom_of(*it);
}

inline bool uses_counted(const Term& term, std::size_t num_rigid_variables)
{
    return std::visit(
        [&]<typename T>(const T& arg) -> bool
        {
            if constexpr (std::is_same_v<T, ParameterPosition>)
                return arg.value >= num_rigid_variables;
            else
                return false;
        },
        term);
}

inline bool atom_uses_counted(const AtomBuilder<FluentTag>& atom, std::size_t num_rigid_variables)
{
    return std::ranges::any_of(atom.terms, [&](const TermBuilder& term) { return uses_counted(term_of(term), num_rigid_variables); });
}

inline std::size_t part_arity(const AtomBuilder<FluentTag>& part, std::size_t num_rigid_variables)
{ return atom_uses_counted(part, num_rigid_variables) ? part.terms.size() - 1 : part.terms.size(); }

inline AtomBuilder<FluentTag> make_initial_atom(PredicateView<FluentTag> predicate, std::size_t counted_position)
{
    const auto arity = static_cast<std::size_t>(predicate.arity());

    auto result = AtomBuilder<FluentTag>();
    result.predicate = predicate.index();

    if (counted_position == arity)
    {
        for (std::size_t i = 0; i < arity; ++i)
            result.terms.emplace_back(ParameterPosition(i));
    }
    else
    {
        const auto counted_index = ParameterPosition(arity - 1);
        for (std::size_t i = 0; i < arity; ++i)
        {
            if (i == counted_position)
                result.terms.emplace_back(counted_index);
            else
                result.terms.emplace_back((i < counted_position) ? ParameterPosition(i) : ParameterPosition(i - 1));
        }
    }

    return result;
}

}

namespace tyr::formalism::unification
{

/// An atom's builder unifies by its predicate and terms (each read as the term it names).
template<FactKind K>
struct structure_traits<invariant::AtomBuilder<K>>
{
    using Type = invariant::AtomBuilder<K>;

    template<typename F>
    static bool zip_terms(const Type& lhs, const Type& rhs, F f)
    {
        if (invariant::predicate_of(lhs) != invariant::predicate_of(rhs) || lhs.terms.size() != rhs.terms.size())
            return false;
        for (std::size_t i = 0; i < lhs.terms.size(); ++i)
            if (!f(invariant::term_of(lhs.terms[i]), invariant::term_of(rhs.terms[i])))
                return false;
        return true;
    }

    template<typename F>
    static Type transform_terms(const Type& value, F f)
    {
        auto result = Type();
        result.parameters = value.parameters;
        result.predicate = value.predicate;
        for (const auto& term : value.terms)
            result.terms.push_back(invariant::term_builder(f(invariant::term_of(term))));
        return result;
    }
};

}

#endif
