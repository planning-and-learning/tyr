// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DOMAIN_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_DOMAIN_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/function_builder.hpp"
#include "tyr/formalism/object_builder.hpp"
#include "tyr/formalism/planning/action_variant_builder.hpp"
#include "tyr/formalism/planning/durative_action_builder.hpp"
#include "tyr/formalism/planning/axiom_builder.hpp"
#include "tyr/formalism/planning/domain_data.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/predicate_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of Domain: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::Domain, C>
{
    urd::key<::tyr::formalism::Domain> index;
    urd::built_t<urd::flat_string, C> name;
    urd::built_t<urd::flat_vector<::tyr::formalism::RequirementKind>, C> requirements;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Predicate<::tyr::formalism::StaticTag>>>, C> static_predicates;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Predicate<::tyr::formalism::FluentTag>>>, C> fluent_predicates;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>>, C> derived_predicates;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Function<::tyr::formalism::StaticTag>>>, C> static_functions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Function<::tyr::formalism::FluentTag>>>, C> fluent_functions;
    urd::built_t<urd::flat_optional<urd::index<::tyr::formalism::Function<::tyr::formalism::TotalCostTag>>>, C> total_cost_function;
    urd::built_t<urd::flat_optional<urd::index<::tyr::formalism::Function<::tyr::formalism::TotalTimeTag>>>, C> total_time_function;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Object>>, C> constants;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>, C> actions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>>>, C> deterministic_actions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::NondeterministicTag>>>, C> nondeterministic_actions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::ProbabilisticTag>>>, C> probabilistic_actions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::GeneralTag>>>, C> general_actions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::DeterministicTag>>>, C> deterministic_durative_actions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::NondeterministicTag>>>, C> nondeterministic_durative_actions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::ProbabilisticTag>>>, C> probabilistic_durative_actions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::GeneralTag>>>, C> general_durative_actions;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>>, C> axioms;
    urd::built_t<urd::flat_vector<::tyr::formalism::Constraint<::tyr::LiftedTag>>, C> constraints;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &builder::name>,
                           urd::field<"requirements", &builder::requirements>,
                           urd::field<"static_predicates", &builder::static_predicates>,
                           urd::field<"fluent_predicates", &builder::fluent_predicates>,
                           urd::field<"derived_predicates", &builder::derived_predicates>,
                           urd::field<"static_functions", &builder::static_functions>,
                           urd::field<"fluent_functions", &builder::fluent_functions>,
                           urd::field<"total_cost_function", &builder::total_cost_function>,
                           urd::field<"total_time_function", &builder::total_time_function>,
                           urd::field<"constants", &builder::constants>,
                           urd::field<"actions", &builder::actions>,
                           urd::field<"deterministic_actions", &builder::deterministic_actions>,
                           urd::field<"nondeterministic_actions", &builder::nondeterministic_actions>,
                           urd::field<"probabilistic_actions", &builder::probabilistic_actions>,
                           urd::field<"general_actions", &builder::general_actions>,
                           urd::field<"deterministic_durative_actions", &builder::deterministic_durative_actions>,
                           urd::field<"nondeterministic_durative_actions", &builder::nondeterministic_durative_actions>,
                           urd::field<"probabilistic_durative_actions", &builder::probabilistic_durative_actions>,
                           urd::field<"general_durative_actions", &builder::general_durative_actions>,
                           urd::field<"axioms", &builder::axioms>,
                           urd::field<"constraints", &builder::constraints>> {};
    }
};

}  // namespace urd

#endif
