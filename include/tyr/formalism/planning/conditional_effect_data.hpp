// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_CONDITIONAL_EFFECT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_CONDITIONAL_EFFECT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>
{
    urd::key<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>> index;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Variable>>, urd::flat> variables;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition;
    urd::index<::tyr::formalism::ConjunctiveEffect<::tyr::LiftedTag>> effect;

    data() = default;

    data(urd::Store<urd::sequence<urd::index<::tyr::formalism::Variable>>, urd::flat> variables_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> condition_,
         urd::index<::tyr::formalism::ConjunctiveEffect<::tyr::LiftedTag>> effect_) :
        index(),
        variables(std::move(variables_)),
        condition(condition_),
        effect(effect_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"variables", &data::variables>, urd::field<"condition", &data::condition>, urd::field<"effect", &data::effect>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>> key() const noexcept
    { return urd::key<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>>(index); }
};

template<>
struct data<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>
{
    urd::key<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>> index;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition;
    urd::index<::tyr::formalism::ConjunctiveEffect<::tyr::GroundTag>> effect;

    data() = default;

    data(urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> condition_,
         urd::index<::tyr::formalism::ConjunctiveEffect<::tyr::GroundTag>> effect_) :
        index(),
        condition(condition_),
        effect(effect_)
    {
    }

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"condition", &data::condition>, urd::field<"effect", &data::effect>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>> key() const noexcept
    { return urd::key<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>>(index); }
};

}

#endif
