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
#include "tyr/formalism/planning/outcome_builder.hpp"
#include "tyr/formalism/planning/probabilistic_effect_builder.hpp"
#include "tyr/formalism/variable_builder.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of Action: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>, C>
{
    urd::key<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>> index;
    urd::flat_string name;
    urd::flat_string original_name;
    ygg::uint_t original_arity = 0;
    std::vector<urd::child<::tyr::formalism::Variable, C>> variables;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>, C> condition;
    std::vector<urd::child<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>, C>> effects;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &builder::name>,
                           urd::field<"original_name", &builder::original_name>,
                           urd::field<"original_arity", &builder::original_arity>,
                           urd::field<"variables", &builder::variables>,
                           urd::field<"condition", &builder::condition>,
                           urd::field<"effects", &builder::effects>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&builder::original_name,
                            &builder::variables,
                            &builder::original_arity,
                            &builder::condition,
                            &builder::effects> {};
    }
};

/// The builder of Action: its record's members, each the counterpart of its record's.
template<::tyr::NatureEnvironment E, typename C>
struct builder<::tyr::formalism::Action<::tyr::LiftedTag, E>, C>
{
    urd::key<::tyr::formalism::Action<::tyr::LiftedTag, E>> index;
    urd::flat_string name;
    urd::flat_string original_name;
    ygg::uint_t original_arity = 0;
    std::vector<urd::child<::tyr::formalism::Variable, C>> variables;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>, C> condition;
    std::vector<urd::child<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>, C>> effects;
    std::vector<::tyr::formalism::ChoiceChild<::tyr::LiftedTag, E, C>> choices;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &builder::name>,
                           urd::field<"original_name", &builder::original_name>,
                           urd::field<"original_arity", &builder::original_arity>,
                           urd::field<"variables", &builder::variables>,
                           urd::field<"condition", &builder::condition>,
                           urd::field<"effects", &builder::effects>,
                           urd::field<"choices", &builder::choices>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&builder::original_name,
                            &builder::variables,
                            &builder::original_arity,
                            &builder::condition,
                            &builder::effects,
                            &builder::choices> {};
    }
};

/// The builder of Action: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>, C>
{
    urd::key<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>> index;
    urd::child<ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>, C> row;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>, C> condition;
    std::vector<urd::child<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>, C>> effects;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"row", &builder::row>,
                           urd::field<"condition", &builder::condition>,
                           urd::field<"effects", &builder::effects>> {};
    }
};

/// The builder of Action: its record's members, each the counterpart of its record's.
template<::tyr::NatureEnvironment E, typename C>
struct builder<::tyr::formalism::Action<::tyr::GroundTag, E>, C>
{
    urd::key<::tyr::formalism::Action<::tyr::GroundTag, E>> index;
    urd::child<ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>, C> row;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>, C> condition;
    std::vector<urd::child<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>, C>> effects;
    std::vector<::tyr::formalism::ChoiceChild<::tyr::GroundTag, E, C>> choices;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"row", &builder::row>,
                           urd::field<"condition", &builder::condition>,
                           urd::field<"effects", &builder::effects>,
                           urd::field<"choices", &builder::choices>> {};
    }
};
}  // namespace urd

#endif
