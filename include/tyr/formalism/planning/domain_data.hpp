// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DOMAIN_DATA_HPP_
#define TYR_FORMALISM_PLANNING_DOMAIN_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::Domain>
{
    urd::key<::tyr::formalism::Domain> index;
    urd::flat_string name;
    urd::Store<urd::sequence<::tyr::formalism::RequirementKind>, urd::flat> requirements;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::StaticTag>>>, urd::flat> static_predicates;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::FluentTag>>>, urd::flat> fluent_predicates;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>>, urd::flat> derived_predicates;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Function<::tyr::formalism::StaticTag>>>, urd::flat> static_functions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Function<::tyr::formalism::FluentTag>>>, urd::flat> fluent_functions;
    urd::flat_optional<urd::index<::tyr::formalism::Function<::tyr::formalism::TotalCostTag>>> total_cost_function;
    urd::flat_optional<urd::index<::tyr::formalism::Function<::tyr::formalism::TotalTimeTag>>> total_time_function;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> constants;
    /// Its actions and durative actions of every environment, as their ActionVariants: what bindings bind.
    urd::Store<urd::sequence<urd::index<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>, urd::flat> actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>>, urd::flat> axioms;

    data() = default;

    data(urd::flat_string name_,
         urd::Store<urd::sequence<::tyr::formalism::RequirementKind>, urd::flat> requirements_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::StaticTag>>>, urd::flat> static_predicates_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::FluentTag>>>, urd::flat> fluent_predicates_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>>, urd::flat> derived_predicates_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Function<::tyr::formalism::StaticTag>>>, urd::flat> static_functions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Function<::tyr::formalism::FluentTag>>>, urd::flat> fluent_functions_,
         urd::flat_optional<urd::index<::tyr::formalism::Function<::tyr::formalism::TotalCostTag>>> total_cost_function_,
         urd::flat_optional<urd::index<::tyr::formalism::Function<::tyr::formalism::TotalTimeTag>>> total_time_function_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> constants_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>, urd::flat> action_variants_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>>, urd::flat> axioms_) :
        index(),
        name(std::move(name_)),
        requirements(std::move(requirements_)),
        static_predicates(std::move(static_predicates_)),
        fluent_predicates(std::move(fluent_predicates_)),
        derived_predicates(std::move(derived_predicates_)),
        static_functions(std::move(static_functions_)),
        fluent_functions(std::move(fluent_functions_)),
        total_cost_function(total_cost_function_),
        total_time_function(total_time_function_),
        constants(std::move(constants_)),
        actions(std::move(action_variants_)),
        axioms(std::move(axioms_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    using fields = urd::Fields<urd::field<"name", &data::name>,
                               urd::field<"requirements", &data::requirements, urd::sorted, urd::unique>,
                               urd::field<"static_predicates", &data::static_predicates, urd::sorted, urd::unique>,
                               urd::field<"fluent_predicates", &data::fluent_predicates, urd::sorted, urd::unique>,
                               urd::field<"derived_predicates", &data::derived_predicates, urd::sorted, urd::unique>,
                               urd::field<"static_functions", &data::static_functions, urd::sorted, urd::unique>,
                               urd::field<"fluent_functions", &data::fluent_functions, urd::sorted, urd::unique>,
                               urd::field<"total_cost_function", &data::total_cost_function>,
                               urd::field<"total_time_function", &data::total_time_function>,
                               urd::field<"constants", &data::constants, urd::sorted, urd::unique>,
                               urd::field<"actions", &data::actions>,
                               urd::field<"axioms", &data::axioms, urd::sorted, urd::unique>>;

    [[nodiscard]] urd::key<::tyr::formalism::Domain> key() const noexcept { return urd::key<::tyr::formalism::Domain>(index); }
};

}

namespace tyr::formalism
{
/// The member holding the F-predicates of a domain.
template<urd::HasFields R, FactKind F>
inline constexpr auto domain_predicates_of =
    tagged_member_pointer<StaticFluentDerivedTags, F, &R::static_predicates, &R::fluent_predicates, &R::derived_predicates>;

/// The member holding the F-functions of a domain.
template<urd::HasFields R, FactKind F>
inline constexpr auto domain_functions_of = tagged_member_pointer<StaticFluentTags, F, &R::static_functions, &R::fluent_functions>;

}

#endif
