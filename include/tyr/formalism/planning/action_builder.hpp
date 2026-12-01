// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_data.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/conditional_effect_builder.hpp"
#include "tyr/formalism/planning/one_of_effect_builder.hpp"
#include "tyr/formalism/planning/probabilistic_effect_builder.hpp"
#include "tyr/formalism/variable_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of Action: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>, C>
{
    urd::key<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>> index;
    urd::built_t<urd::flat_string, C> name;
    urd::built_t<urd::flat_string, C> original_name;
    urd::built_t<ygg::uint_t, C> original_arity = 0;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Variable>>, C> variables;
    urd::built_t<urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>>, C> condition;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>>, C> effects;
    urd::built_t<urd::flat_vector<::tyr::formalism::Constraint<::tyr::LiftedTag>>, C> preferences;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &builder::name>,
                           urd::field<"original_name", &builder::original_name>,
                           urd::field<"original_arity", &builder::original_arity>,
                           urd::field<"variables", &builder::variables>,
                           urd::field<"condition", &builder::condition>,
                           urd::field<"effects", &builder::effects>,
                           urd::field<"preferences", &builder::preferences>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&builder::original_name,
                            &builder::variables,
                            &builder::original_arity,
                            &builder::condition,
                            &builder::effects,
                            &builder::preferences> {};
    }
};

/// The builder of Action: its record's members, each in its built form (urd::built_t).
template<::tyr::NatureEnvironment E, typename C>
struct builder<::tyr::formalism::Action<::tyr::LiftedTag, E>, C>
{
    urd::key<::tyr::formalism::Action<::tyr::LiftedTag, E>> index;
    urd::built_t<urd::flat_string, C> name;
    urd::built_t<urd::flat_string, C> original_name;
    urd::built_t<ygg::uint_t, C> original_arity = 0;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Variable>>, C> variables;
    urd::built_t<urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>>, C> condition;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>>, C> effects;
    urd::built_t<urd::flat_vector<::tyr::formalism::Choice<::tyr::LiftedTag, E>>, C> choices;
    urd::built_t<urd::flat_vector<::tyr::formalism::Constraint<::tyr::LiftedTag>>, C> preferences;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &builder::name>,
                           urd::field<"original_name", &builder::original_name>,
                           urd::field<"original_arity", &builder::original_arity>,
                           urd::field<"variables", &builder::variables>,
                           urd::field<"condition", &builder::condition>,
                           urd::field<"effects", &builder::effects>,
                           urd::field<"choices", &builder::choices>,
                           urd::field<"preferences", &builder::preferences>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&builder::original_name,
                            &builder::variables,
                            &builder::original_arity,
                            &builder::condition,
                            &builder::effects,
                            &builder::choices,
                            &builder::preferences> {};
    }
};

/// The builder of Action: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>, C>
{
    urd::key<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>> index;
    urd::built_t<urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>, C> row;
    urd::built_t<urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>>, C> condition;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>>, C> effects;
    urd::built_t<urd::flat_vector<::tyr::formalism::Constraint<::tyr::GroundTag>>, C> preferences;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"row", &builder::row>,
                           urd::field<"condition", &builder::condition>,
                           urd::field<"effects", &builder::effects>,
                           urd::field<"preferences", &builder::preferences>> {};
    }
};

/// The builder of Action: its record's members, each in its built form (urd::built_t).
template<::tyr::NatureEnvironment E, typename C>
struct builder<::tyr::formalism::Action<::tyr::GroundTag, E>, C>
{
    urd::key<::tyr::formalism::Action<::tyr::GroundTag, E>> index;
    urd::built_t<urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>, C> row;
    urd::built_t<urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>>, C> condition;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>>, C> effects;
    urd::built_t<urd::flat_vector<::tyr::formalism::Choice<::tyr::GroundTag, E>>, C> choices;
    urd::built_t<urd::flat_vector<::tyr::formalism::Constraint<::tyr::GroundTag>>, C> preferences;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"row", &builder::row>,
                           urd::field<"condition", &builder::condition>,
                           urd::field<"effects", &builder::effects>,
                           urd::field<"choices", &builder::choices>,
                           urd::field<"preferences", &builder::preferences>> {};
    }
};
}  // namespace urd

#endif
