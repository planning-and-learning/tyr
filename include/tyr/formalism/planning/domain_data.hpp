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
    /// Its actions, one list per environment their effects need.
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>>>, urd::flat> deterministic_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::NondeterministicTag>>>, urd::flat> nondeterministic_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::ProbabilisticTag>>>, urd::flat> probabilistic_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::GeneralTag>>>, urd::flat> general_actions;
    /// Its durative actions, one list per environment (each holds its start, which no action list holds).
    urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::DeterministicTag>>>, urd::flat>
        deterministic_durative_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::NondeterministicTag>>>, urd::flat>
        nondeterministic_durative_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::ProbabilisticTag>>>, urd::flat>
        probabilistic_durative_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::GeneralTag>>>, urd::flat> general_durative_actions;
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
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>>>, urd::flat> deterministic_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::NondeterministicTag>>>, urd::flat> nondeterministic_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::ProbabilisticTag>>>, urd::flat> probabilistic_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::GeneralTag>>>, urd::flat> general_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::DeterministicTag>>>, urd::flat>
             deterministic_durative_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::NondeterministicTag>>>, urd::flat>
             nondeterministic_durative_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::ProbabilisticTag>>>, urd::flat>
             probabilistic_durative_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::GeneralTag>>>, urd::flat> general_durative_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>>, urd::flat> axioms_) :
        index(),
        name(std::move(name_)),
        requirements(std::move(requirements_)),
        static_predicates(std::move(static_predicates_)),
        fluent_predicates(std::move(fluent_predicates_)),
        derived_predicates(std::move(derived_predicates_)),
        static_functions(std::move(static_functions_)),
        fluent_functions(std::move(fluent_functions_)),
        total_cost_function(std::move(total_cost_function_)),
        total_time_function(std::move(total_time_function_)),
        constants(std::move(constants_)),
        actions(std::move(action_variants_)),
        deterministic_actions(std::move(deterministic_actions_)),
        nondeterministic_actions(std::move(nondeterministic_actions_)),
        probabilistic_actions(std::move(probabilistic_actions_)),
        general_actions(std::move(general_actions_)),
        deterministic_durative_actions(std::move(deterministic_durative_actions_)),
        nondeterministic_durative_actions(std::move(nondeterministic_durative_actions_)),
        probabilistic_durative_actions(std::move(probabilistic_durative_actions_)),
        general_durative_actions(std::move(general_durative_actions_)),
        axioms(std::move(axioms_))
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
                           urd::field<"total_cost_function", &data::total_cost_function>,
                           urd::field<"total_time_function", &data::total_time_function>,
                           urd::field<"constants", &data::constants, urd::sorted, urd::unique>,
                           urd::field<"actions", &data::actions>,
                           urd::field<"deterministic_actions", &data::deterministic_actions, urd::sorted, urd::unique>,
                           urd::field<"nondeterministic_actions", &data::nondeterministic_actions, urd::sorted, urd::unique>,
                           urd::field<"probabilistic_actions", &data::probabilistic_actions, urd::sorted, urd::unique>,
                           urd::field<"general_actions", &data::general_actions, urd::sorted, urd::unique>,
                           urd::field<"deterministic_durative_actions", &data::deterministic_durative_actions, urd::sorted, urd::unique>,
                           urd::field<"nondeterministic_durative_actions", &data::nondeterministic_durative_actions, urd::sorted, urd::unique>,
                           urd::field<"probabilistic_durative_actions", &data::probabilistic_durative_actions, urd::sorted, urd::unique>,
                           urd::field<"general_durative_actions", &data::general_durative_actions, urd::sorted, urd::unique>,
                           urd::field<"axioms", &data::axioms, urd::sorted, urd::unique>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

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
/// The member holding a domain's actions of environment E, and its durative actions of E.
template<urd::HasFields R, EnvironmentTag E>
inline constexpr auto domain_actions_of =
    tagged_member_pointer<EnvironmentTags, E, &R::deterministic_actions, &R::nondeterministic_actions, &R::probabilistic_actions, &R::general_actions>;

template<urd::HasFields R, EnvironmentTag E>
inline constexpr auto domain_durative_actions_of = tagged_member_pointer<EnvironmentTags,
                                                                         E,
                                                                         &R::deterministic_durative_actions,
                                                                         &R::nondeterministic_durative_actions,
                                                                         &R::probabilistic_durative_actions,
                                                                         &R::general_durative_actions>;

}

#endif
