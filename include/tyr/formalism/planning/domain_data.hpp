// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DOMAIN_DATA_HPP_
#define TYR_FORMALISM_PLANNING_DOMAIN_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/tags.hpp>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::Domain>
{
    urd::key<::tyr::formalism::Domain> index;
    urd::flat_string name;
    urd::flat_vector<::tyr::formalism::RequirementKind> requirements;
    urd::flat_vector<urd::index<::tyr::formalism::Predicate<::tyr::formalism::StaticTag>>> static_predicates;
    urd::flat_vector<urd::index<::tyr::formalism::Predicate<::tyr::formalism::FluentTag>>> fluent_predicates;
    urd::flat_vector<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>> derived_predicates;
    urd::flat_vector<urd::index<::tyr::formalism::Function<::tyr::formalism::StaticTag>>> static_functions;
    urd::flat_vector<urd::index<::tyr::formalism::Function<::tyr::formalism::FluentTag>>> fluent_functions;
    urd::flat_vector<urd::index<::tyr::formalism::Function<::tyr::formalism::AuxiliaryTag>>> auxiliary_functions;
    urd::flat_vector<urd::index<::tyr::formalism::Object>> constants;
    urd::flat_vector<urd::index<::tyr::formalism::Action<::tyr::LiftedTag>>> actions;
    urd::flat_vector<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>> axioms;
    /// Its formulas over the state trajectory (PDDL 3 domain constraints), each task's beside its own.
    urd::flat_vector<::tyr::formalism::Constraint> constraints;

    data() = default;

    data(urd::flat_string name_,
         urd::flat_vector<::tyr::formalism::RequirementKind> requirements_,
         urd::flat_vector<urd::index<::tyr::formalism::Predicate<::tyr::formalism::StaticTag>>> static_predicates_,
         urd::flat_vector<urd::index<::tyr::formalism::Predicate<::tyr::formalism::FluentTag>>> fluent_predicates_,
         urd::flat_vector<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>> derived_predicates_,
         urd::flat_vector<urd::index<::tyr::formalism::Function<::tyr::formalism::StaticTag>>> static_functions_,
         urd::flat_vector<urd::index<::tyr::formalism::Function<::tyr::formalism::FluentTag>>> fluent_functions_,
         urd::flat_vector<urd::index<::tyr::formalism::Function<::tyr::formalism::AuxiliaryTag>>> auxiliary_functions_,
         urd::flat_vector<urd::index<::tyr::formalism::Object>> constants_,
         urd::flat_vector<urd::index<::tyr::formalism::Action<::tyr::LiftedTag>>> actions_,
         urd::flat_vector<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>> axioms_,
         urd::flat_vector<::tyr::formalism::Constraint> constraints_) :
        index(),
        name(std::move(name_)),
        requirements(std::move(requirements_)),
        static_predicates(std::move(static_predicates_)),
        fluent_predicates(std::move(fluent_predicates_)),
        derived_predicates(std::move(derived_predicates_)),
        static_functions(std::move(static_functions_)),
        fluent_functions(std::move(fluent_functions_)),
        auxiliary_functions(std::move(auxiliary_functions_)),
        constants(std::move(constants_)),
        actions(std::move(actions_)),
        axioms(std::move(axioms_)),
        constraints(std::move(constraints_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &data::name>,
                           urd::field<"requirements", &data::requirements, urd::sorted, urd::unique>,
                           urd::field<"static_predicates", &data::static_predicates, urd::sorted, urd::unique>,
                           urd::field<"fluent_predicates", &data::fluent_predicates, urd::sorted, urd::unique>,
                           urd::field<"derived_predicates", &data::derived_predicates, urd::sorted, urd::unique>,
                           urd::field<"static_functions", &data::static_functions, urd::sorted, urd::unique>,
                           urd::field<"fluent_functions", &data::fluent_functions, urd::sorted, urd::unique>,
                           urd::field<"auxiliary_functions", &data::auxiliary_functions>,
                           urd::field<"constants", &data::constants, urd::sorted, urd::unique>,
                           urd::field<"actions", &data::actions, urd::sorted, urd::unique>,
                           urd::field<"axioms", &data::axioms, urd::sorted, urd::unique>,
                           urd::field<"constraints", &data::constraints>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Domain> key() const noexcept { return urd::key<::tyr::formalism::Domain>(index); }
};

}

namespace tyr::formalism
{
/// The member holding the F-predicates of a domain.
template<FactKind F>
inline constexpr auto domain_predicates_of = tagged_member_pointer<StaticFluentDerivedTags,
                                                                   F,
                                                                   &urd::data<Domain>::static_predicates,
                                                                   &urd::data<Domain>::fluent_predicates,
                                                                   &urd::data<Domain>::derived_predicates>;

/// The member holding the F-functions of a domain.
template<FactKind F>
inline constexpr auto domain_functions_of =
    tagged_member_pointer<StaticFluentTags, F, &urd::data<Domain>::static_functions, &urd::data<Domain>::fluent_functions>;
}

#endif
