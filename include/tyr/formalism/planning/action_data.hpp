// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_DATA_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/tags.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace urd
{

/// A deterministic action: its name, parameters, precondition, conditional effects (no choices of nature) and its precondition preferences (PDDL 3), each a PreferenceConstraint
/// (under a forall QuantifiedConstraint for a universal one) over a state formula whose atom reads the action's parameters
/// first: counted where an application violates them (a durative action's at start and over all ones at its start).
template<>
struct data<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>>
{
    urd::key<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>> index;
    urd::flat_string name;
    urd::flat_string original_name;
    ygg::uint_t original_arity = 0;
    urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition;
    urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>> effects;
    urd::flat_vector<::tyr::formalism::Constraint<::tyr::LiftedTag>> preferences;

    data() = default;

    data(urd::flat_string name_,
         urd::flat_string original_name_,
         ygg::uint_t original_arity_,
         urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition_,
         urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>> effects_,
         urd::flat_vector<::tyr::formalism::Constraint<::tyr::LiftedTag>> preferences_) :
        index(),
        name(std::move(name_)),
        original_name(std::move(original_name_)),
        original_arity(std::move(original_arity_)),
        variables(std::move(variables_)),
        condition(std::move(condition_)),
        effects(std::move(effects_)),
        preferences(std::move(preferences_))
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
                           urd::field<"original_name", &data::original_name>,
                           urd::field<"original_arity", &data::original_arity>,
                           urd::field<"variables", &data::variables>,
                           urd::field<"condition", &data::condition>,
                           urd::field<"effects", &data::effects, urd::sorted, urd::unique>,
                           urd::field<"preferences", &data::preferences>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&data::original_name,
                            &data::variables,
                            &data::original_arity,
                            &data::condition,
                            &data::effects,
                            &data::preferences> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>> key() const noexcept { return urd::key<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>>(index); }
};

/// An action whose effects need environment E: its name, parameters, precondition, conditional effects, the choices of
/// nature of E (none for a deterministic one) and its precondition preferences (PDDL 3), each a PreferenceConstraint
/// (under a forall QuantifiedConstraint for a universal one) over a state formula whose atom reads the action's parameters
/// first: counted where an application violates them (a durative action's at start and over all ones at its start).
template<::tyr::NatureEnvironment E>
struct data<::tyr::formalism::Action<::tyr::LiftedTag, E>>
{
    urd::key<::tyr::formalism::Action<::tyr::LiftedTag, E>> index;
    urd::flat_string name;
    urd::flat_string original_name;
    ygg::uint_t original_arity = 0;
    urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition;
    urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>> effects;
    urd::flat_vector<::tyr::formalism::Choice<::tyr::LiftedTag, E>> choices;
    urd::flat_vector<::tyr::formalism::Constraint<::tyr::LiftedTag>> preferences;

    data() = default;

    data(urd::flat_string name_,
         urd::flat_string original_name_,
         ygg::uint_t original_arity_,
         urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition_,
         urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>> effects_,
         urd::flat_vector<::tyr::formalism::Choice<::tyr::LiftedTag, E>> choices_,
         urd::flat_vector<::tyr::formalism::Constraint<::tyr::LiftedTag>> preferences_) :
        index(),
        name(std::move(name_)),
        original_name(std::move(original_name_)),
        original_arity(std::move(original_arity_)),
        variables(std::move(variables_)),
        condition(std::move(condition_)),
        effects(std::move(effects_)),
        choices(std::move(choices_)),
        preferences(std::move(preferences_))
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
                           urd::field<"original_name", &data::original_name>,
                           urd::field<"original_arity", &data::original_arity>,
                           urd::field<"variables", &data::variables>,
                           urd::field<"condition", &data::condition>,
                           urd::field<"effects", &data::effects, urd::sorted, urd::unique>,
                           urd::field<"choices", &data::choices>,
                           urd::field<"preferences", &data::preferences>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&data::original_name,
                            &data::variables,
                            &data::original_arity,
                            &data::condition,
                            &data::effects,
                            &data::choices,
                            &data::preferences> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Action<::tyr::LiftedTag, E>> key() const noexcept { return urd::key<::tyr::formalism::Action<::tyr::LiftedTag, E>>(index); }
};

/// A ground action whose effects need environment E: its binding (row), condition, effects and choices, one per binding of
/// each lifted choice's variables. Its effects are part of it: the row binds only the variables that are not an effect's.
template<>
struct data<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>>
{
    urd::key<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>> index;
    urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>> row;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition;
    urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>> effects;
    urd::flat_vector<::tyr::formalism::Constraint<::tyr::GroundTag>> preferences;

    data() = default;

    data(urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>> row_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition_,
         urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>> effects_,
         urd::flat_vector<::tyr::formalism::Constraint<::tyr::GroundTag>> preferences_) :
        index(),
        row(std::move(row_)),
        condition(std::move(condition_)),
        effects(std::move(effects_)),
        preferences(std::move(preferences_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"row", &data::row>,
                           urd::field<"condition", &data::condition>,
                           urd::field<"effects", &data::effects, urd::sorted, urd::unique>,
                           urd::field<"preferences", &data::preferences>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>> key() const noexcept { return urd::key<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>>(index); }
};

/// A ground action whose effects need environment E: its binding (row), condition, effects and choices, one per binding of
/// each lifted choice's variables, and its precondition preferences ground under its binding. Its effects are part of it: the row binds only the variables that are not an effect's.
template<::tyr::NatureEnvironment E>
struct data<::tyr::formalism::Action<::tyr::GroundTag, E>>
{
    urd::key<::tyr::formalism::Action<::tyr::GroundTag, E>> index;
    urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>> row;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition;
    urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>> effects;
    urd::flat_vector<::tyr::formalism::Choice<::tyr::GroundTag, E>> choices;
    urd::flat_vector<::tyr::formalism::Constraint<::tyr::GroundTag>> preferences;

    data() = default;

    data(urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>> row_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition_,
         urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>> effects_,
         urd::flat_vector<::tyr::formalism::Choice<::tyr::GroundTag, E>> choices_,
         urd::flat_vector<::tyr::formalism::Constraint<::tyr::GroundTag>> preferences_) :
        index(),
        row(std::move(row_)),
        condition(std::move(condition_)),
        effects(std::move(effects_)),
        choices(std::move(choices_)),
        preferences(std::move(preferences_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"row", &data::row>,
                           urd::field<"condition", &data::condition>,
                           urd::field<"effects", &data::effects, urd::sorted, urd::unique>,
                           urd::field<"choices", &data::choices>,
                           urd::field<"preferences", &data::preferences>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Action<::tyr::GroundTag, E>> key() const noexcept { return urd::key<::tyr::formalism::Action<::tyr::GroundTag, E>>(index); }
};
}  // namespace urd

namespace tyr::formalism
{
template<TaskKind T, EnvironmentTag E>
using ActionData = urd::data<Action<T, E>>;
}

#endif
