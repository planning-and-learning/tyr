// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ONE_OF_EFFECT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_ONE_OF_EFFECT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A oneof under its forall variables and when condition: when it fires, for each binding of its variables, nature picks
/// one of its outcomes.
template<::tyr::formalism::OneOfEnvironment E>
struct data<::tyr::formalism::OneOfEffect<::tyr::LiftedTag, E>>
{
    urd::key<::tyr::formalism::OneOfEffect<::tyr::LiftedTag, E>> index;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Variable>>, urd::flat> variables;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Outcome<::tyr::LiftedTag, E>>>, urd::flat> outcomes;

    data() = default;

    data(urd::Store<urd::sequence<urd::index<::tyr::formalism::Variable>>, urd::flat> variables_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Outcome<::tyr::LiftedTag, E>>>, urd::flat> outcomes_) :
        index(),
        variables(std::move(variables_)),
        condition(std::move(condition_)),
        outcomes(std::move(outcomes_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variables", &data::variables>,
                           urd::field<"condition", &data::condition>,
                           urd::field<"outcomes", &data::outcomes>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::OneOfEffect<::tyr::LiftedTag, E>> key() const noexcept { return urd::key<::tyr::formalism::OneOfEffect<::tyr::LiftedTag, E>>(index); }
};

/// A ground oneof: its condition and outcomes for one binding of its variables.
template<::tyr::formalism::OneOfEnvironment E>
struct data<::tyr::formalism::OneOfEffect<::tyr::GroundTag, E>>
{
    urd::key<::tyr::formalism::OneOfEffect<::tyr::GroundTag, E>> index;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Outcome<::tyr::GroundTag, E>>>, urd::flat> outcomes;

    data() = default;

    data(urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Outcome<::tyr::GroundTag, E>>>, urd::flat> outcomes_) :
        index(),
        condition(std::move(condition_)),
        outcomes(std::move(outcomes_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"condition", &data::condition>,
                           urd::field<"outcomes", &data::outcomes>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::OneOfEffect<::tyr::GroundTag, E>> key() const noexcept { return urd::key<::tyr::formalism::OneOfEffect<::tyr::GroundTag, E>>(index); }
};
}  // namespace urd

#endif
