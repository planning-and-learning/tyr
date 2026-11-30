// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_DATA_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace urd
{

template<>
struct data<::tyr::formalism::Action<::tyr::LiftedTag>>
{
    urd::key<::tyr::formalism::Action<::tyr::LiftedTag>> index;
    urd::flat_string name;
    urd::flat_string original_name;
    ygg::uint_t original_arity = 0;
    urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition;
    urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>> effects;
    /// Nature's choices (oneof, probabilistic effects); none in a deterministic task.
    urd::flat_vector<urd::index<::tyr::formalism::ChoiceEffect<::tyr::LiftedTag>>> choices;
    /// A durative action's duration, over-all and end parts; none for an instantaneous action.
    urd::flat_optional<urd::index<::tyr::formalism::TemporalPart<::tyr::LiftedTag>>> temporal_part;
    /// Its precondition preferences (PDDL 3), each a PreferenceConstraint (under a forall QuantifiedConstraint for a universal one)
    /// over a state formula whose atom reads the action's parameters first: counted where an application violates them
    /// (a durative action's at start and over all ones at its start); a durative action's at end ones at its end.
    urd::flat_vector<::tyr::formalism::Constraint> preferences;
    urd::flat_vector<::tyr::formalism::Constraint> end_preferences;

    data() = default;

    data(urd::flat_string name_,
         urd::flat_string original_name_,
         ygg::uint_t original_arity_,
         urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition_,
         urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>> effects_,
         urd::flat_vector<urd::index<::tyr::formalism::ChoiceEffect<::tyr::LiftedTag>>> choices_,
         const urd::flat_optional<urd::index<::tyr::formalism::TemporalPart<::tyr::LiftedTag>>>& temporal_part_,
         urd::flat_vector<::tyr::formalism::Constraint> preferences_,
         urd::flat_vector<::tyr::formalism::Constraint> end_preferences_) :
        index(),
        name(std::move(name_)),
        original_name(std::move(original_name_)),
        original_arity(original_arity_),
        variables(std::move(variables_)),
        condition(condition_),
        effects(std::move(effects_)),
        choices(std::move(choices_)),
        temporal_part(temporal_part_),
        preferences(std::move(preferences_)),
        end_preferences(std::move(end_preferences_))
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
                           urd::field<"temporal_part", &data::temporal_part>,
                           urd::field<"preferences", &data::preferences>,
                           urd::field<"end_preferences", &data::end_preferences>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&data::original_name,
                            &data::variables,
                            &data::original_arity,
                            &data::condition,
                            &data::effects,
                            &data::choices,
                            &data::temporal_part,
                            &data::preferences,
                            &data::end_preferences> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Action<::tyr::LiftedTag>> key() const noexcept
    { return urd::key<::tyr::formalism::Action<::tyr::LiftedTag>>(index); }
};

template<>
struct data<::tyr::formalism::Action<::tyr::GroundTag>>
{
    urd::key<::tyr::formalism::Action<::tyr::GroundTag>> index;
    urd::key<::tyr::formalism::Action<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::Action<::tyr::LiftedTag>>> row;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition;
    urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>> effects;
    /// Nature's choices, one per binding of each lifted choice effect's variables; none in a deterministic task.
    urd::flat_vector<urd::index<::tyr::formalism::ChoiceEffect<::tyr::GroundTag>>> choices;
    /// A durative action's duration, over-all and end parts; none for an instantaneous action.
    urd::flat_optional<urd::index<::tyr::formalism::TemporalPart<::tyr::GroundTag>>> temporal_part;

    data() = default;

    data(urd::key<::tyr::formalism::Action<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::Action<::tyr::LiftedTag>>> row_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition_,
         urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>> effects_,
         urd::flat_vector<urd::index<::tyr::formalism::ChoiceEffect<::tyr::GroundTag>>> choices_,
         const urd::flat_optional<urd::index<::tyr::formalism::TemporalPart<::tyr::GroundTag>>>& temporal_part_) :
        index(),
        row(row_),
        condition(condition_),
        effects(std::move(effects_)),
        choices(std::move(choices_)),
        temporal_part(temporal_part_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    // Have to include effects because row only binds objects to non-effect quantified variables.
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"row", &data::row>,
                           urd::field<"condition", &data::condition>,
                           urd::field<"effects", &data::effects, urd::sorted, urd::unique>,
                           urd::field<"choices", &data::choices>,
                           urd::field<"temporal_part", &data::temporal_part>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Action<::tyr::GroundTag>> key() const noexcept
    { return urd::key<::tyr::formalism::Action<::tyr::GroundTag>>(index); }
};

}

namespace tyr::formalism
{
template<TaskKind T>
using ActionData = urd::data<Action<T>>;
}

#endif
