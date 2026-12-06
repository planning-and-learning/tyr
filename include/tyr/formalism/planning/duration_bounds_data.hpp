// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DURATION_BOUNDS_DATA_HPP_
#define TYR_FORMALISM_PLANNING_DURATION_BOUNDS_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace urd
{

/// The bounds on a durative action's duration at one of its instants, held in place (no index of its own): lower bounds
/// (?duration >= e), upper bounds (?duration <= e), and the strict ones (> and <) apart; = gives a lower and an upper
/// bound. Over the action's variables.
template<::tyr::TaskKind T>
struct data<::tyr::formalism::DurationBounds<T>>
{
    urd::Store<urd::sequence<::tyr::formalism::FunctionExpression<T>>, urd::flat> min;
    urd::Store<urd::sequence<::tyr::formalism::FunctionExpression<T>>, urd::flat> strict_min;
    urd::Store<urd::sequence<::tyr::formalism::FunctionExpression<T>>, urd::flat> max;
    urd::Store<urd::sequence<::tyr::formalism::FunctionExpression<T>>, urd::flat> strict_max;

    data() = default;

    data(urd::Store<urd::sequence<::tyr::formalism::FunctionExpression<T>>, urd::flat> min_,
         urd::Store<urd::sequence<::tyr::formalism::FunctionExpression<T>>, urd::flat> strict_min_,
         urd::Store<urd::sequence<::tyr::formalism::FunctionExpression<T>>, urd::flat> max_,
         urd::Store<urd::sequence<::tyr::formalism::FunctionExpression<T>>, urd::flat> strict_max_) :
        min(std::move(min_)),
        strict_min(std::move(strict_min_)),
        max(std::move(max_)),
        strict_max(std::move(strict_max_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"min", &data::min>,
                           urd::field<"strict_min", &data::strict_min>,
                           urd::field<"max", &data::max>,
                           urd::field<"strict_max", &data::strict_max>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

}

#endif
