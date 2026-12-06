// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_PROGRAM_DATA_HPP_
#define TYR_FORMALISM_DATALOG_PROGRAM_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/tags.hpp>
#include <utility>

namespace urd
{

template<::tyr::TaskKind T>
struct data<::tyr::formalism::Program<T>>
{
    urd::key<::tyr::formalism::Program<T>> index;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::StaticTag>>>, urd::flat> static_predicates;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::FluentTag>>>, urd::flat> fluent_predicates;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>>, urd::flat> derived_predicates;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Function<::tyr::formalism::StaticTag>>>, urd::flat> static_functions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Function<::tyr::formalism::FluentTag>>>, urd::flat> fluent_functions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> objects;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_atoms;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_atoms;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>>>, urd::flat> derived_atoms;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_fterm_values;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_fterm_values;
    urd::flat_optional<urd::index<::tyr::formalism::RuleBody<::tyr::GroundTag>>> goal;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Rule<T>>>, urd::flat> rules;

    data() = default;

    data(urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::StaticTag>>>, urd::flat> static_predicates_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::FluentTag>>>, urd::flat> fluent_predicates_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>>, urd::flat> derived_predicates_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Function<::tyr::formalism::StaticTag>>>, urd::flat> static_functions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Function<::tyr::formalism::FluentTag>>>, urd::flat> fluent_functions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> objects_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_atoms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_atoms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>>>, urd::flat> derived_atoms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_fterm_values_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_fterm_values_,
         urd::flat_optional<urd::index<::tyr::formalism::RuleBody<::tyr::GroundTag>>> goal_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Rule<T>>>, urd::flat> rules_) :
        index(),
        static_predicates(std::move(static_predicates_)),
        fluent_predicates(std::move(fluent_predicates_)),
        derived_predicates(std::move(derived_predicates_)),
        static_functions(std::move(static_functions_)),
        fluent_functions(std::move(fluent_functions_)),
        objects(std::move(objects_)),
        static_atoms(std::move(static_atoms_)),
        fluent_atoms(std::move(fluent_atoms_)),
        derived_atoms(std::move(derived_atoms_)),
        static_fterm_values(std::move(static_fterm_values_)),
        fluent_fterm_values(std::move(fluent_fterm_values_)),
        goal(std::move(goal_)),
        rules(std::move(rules_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"static_predicates", &data::static_predicates, urd::sorted, urd::unique>,
                           urd::field<"fluent_predicates", &data::fluent_predicates, urd::sorted, urd::unique>,
                           urd::field<"derived_predicates", &data::derived_predicates, urd::sorted, urd::unique>,
                           urd::field<"static_functions", &data::static_functions, urd::sorted, urd::unique>,
                           urd::field<"fluent_functions", &data::fluent_functions, urd::sorted, urd::unique>,
                           urd::field<"objects", &data::objects, urd::sorted, urd::unique>,
                           urd::field<"static_atoms", &data::static_atoms, urd::sorted, urd::unique>,
                           urd::field<"fluent_atoms", &data::fluent_atoms, urd::sorted, urd::unique>,
                           urd::field<"derived_atoms", &data::derived_atoms, urd::sorted, urd::unique>,
                           urd::field<"static_fterm_values", &data::static_fterm_values, urd::sorted, urd::unique>,
                           urd::field<"fluent_fterm_values", &data::fluent_fterm_values, urd::sorted, urd::unique>,
                           urd::field<"goal", &data::goal>,
                           urd::field<"rules", &data::rules, urd::sorted, urd::unique>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Program<T>> key() const noexcept { return urd::key<::tyr::formalism::Program<T>>(index); }
};

}

namespace tyr::formalism
{
/// The member holding the F-predicates of a program.
template<urd::HasFields R, FactKind F>
inline constexpr auto program_predicates_of = tagged_member_pointer<StaticFluentDerivedTags,
                                                                    F,
                                                                    &R::static_predicates,
                                                                    &R::fluent_predicates,
                                                                    &R::derived_predicates>;

/// The member holding the F-functions of a program.
template<urd::HasFields R, FactKind F>
inline constexpr auto program_functions_of =
    tagged_member_pointer<StaticFluentTags, F, &R::static_functions, &R::fluent_functions>;

/// The member holding the F-atoms of a program.
template<urd::HasFields R, FactKind F>
inline constexpr auto program_atoms_of = tagged_member_pointer<StaticFluentDerivedTags,
                                                               F,
                                                               &R::static_atoms,
                                                               &R::fluent_atoms,
                                                               &R::derived_atoms>;

/// The member holding the F-function term values of a program.
template<urd::HasFields R, FactKind F>
inline constexpr auto program_fterm_values_of =
    tagged_member_pointer<StaticFluentTags, F, &R::static_fterm_values, &R::fluent_fterm_values>;
}

#endif
