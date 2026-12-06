// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DURATIVE_ACTION_DATA_HPP_
#define TYR_FORMALISM_PLANNING_DURATIVE_ACTION_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/duration_bounds_data.hpp"
#include "tyr/formalism/planning/timed_effect_data.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace urd
{

/// A durative action (PDDL 2.1) whose effects need environment E, as what happens at its two instants and what spans
/// them: its start and its end, each an instantaneous Action<T, E> (its condition, effects and choices then; the end's
/// variables are the start's, and the start's binding binds both), the bounds on its duration at each (evaluated when
/// it starts, and again when it ends), the condition that holds while it runs (over all), and its timed effects (each
/// at its end, its condition timed earlier too).
template<::tyr::TaskKind T, ::tyr::EnvironmentTag E>
struct data<::tyr::formalism::DurativeAction<T, E>>
{
    urd::key<::tyr::formalism::DurativeAction<T, E>> index;
    urd::index<::tyr::formalism::Action<T, E>> start;
    urd::index<::tyr::formalism::Action<T, E>> end;
    urd::data<::tyr::formalism::DurationBounds<T>> start_bounds;
    urd::data<::tyr::formalism::DurationBounds<T>> end_bounds;
    urd::index<::tyr::formalism::ConjunctiveCondition<T>> over_all;
    urd::Store<urd::sequence<urd::data<::tyr::formalism::TimedEffect<T>>>, urd::flat> timed_effects;

    data() = default;

    data(urd::index<::tyr::formalism::Action<T, E>> start_,
         urd::index<::tyr::formalism::Action<T, E>> end_,
         urd::data<::tyr::formalism::DurationBounds<T>> start_bounds_,
         urd::data<::tyr::formalism::DurationBounds<T>> end_bounds_,
         urd::index<::tyr::formalism::ConjunctiveCondition<T>> over_all_,
         urd::Store<urd::sequence<urd::data<::tyr::formalism::TimedEffect<T>>>, urd::flat> timed_effects_) :
        index(),
        start(start_),
        end(end_),
        start_bounds(std::move(start_bounds_)),
        end_bounds(std::move(end_bounds_)),
        over_all(over_all_),
        timed_effects(std::move(timed_effects_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"start", &data::start>,
                           urd::field<"end", &data::end>,
                           urd::field<"start_bounds", &data::start_bounds>,
                           urd::field<"end_bounds", &data::end_bounds>,
                           urd::field<"over_all", &data::over_all>,
                           urd::field<"timed_effects", &data::timed_effects>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::DurativeAction<T, E>> key() const noexcept { return urd::key<::tyr::formalism::DurativeAction<T, E>>(index); }
};

}

#endif
