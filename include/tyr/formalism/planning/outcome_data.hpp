// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_OUTCOME_DATA_HPP_
#define TYR_FORMALISM_PLANNING_OUTCOME_DATA_HPP_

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

namespace urd
{

/// One outcome of a choice of nature in environment E: the flat conditional effects that happen when nature picks it, and
/// the choices of E nested in it (none: nothing more happens). Their variables and conditions extend those of the choice
/// that holds the outcome.
template<::tyr::TaskKind T, ::tyr::NatureEnvironment E>
struct data<::tyr::formalism::Outcome<T, E>>
{
    urd::key<::tyr::formalism::Outcome<T, E>> index;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::ConditionalEffect<T>>>, urd::flat> effects;
    urd::Store<urd::sequence<::tyr::formalism::Choice<T, E>>, urd::flat> choices;

    data() = default;

    data(urd::Store<urd::sequence<urd::index<::tyr::formalism::ConditionalEffect<T>>>, urd::flat> effects_,
         urd::Store<urd::sequence<::tyr::formalism::Choice<T, E>>, urd::flat> choices_) :
        index(),
        effects(std::move(effects_)),
        choices(std::move(choices_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"effects", &data::effects>,
                           urd::field<"choices", &data::choices>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Outcome<T, E>> key() const noexcept { return urd::key<::tyr::formalism::Outcome<T, E>>(index); }
};
}  // namespace urd

#endif
