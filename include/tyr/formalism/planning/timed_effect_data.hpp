// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TIMED_EFFECT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_TIMED_EFFECT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// A durative action's conditional effect at its end whose condition is timed earlier too, held in place (no index of its
/// own): the part of its condition at the action's start (which enables it), the part over all (which, failing while the
/// action runs, disables it), and the effect, whose condition is the part at the end. A start records the ones whose
/// start part holds; the end applies those still enabled whose end part holds.
template<::tyr::TaskKind T>
struct data<::tyr::formalism::TimedEffect<T>>
{
    urd::index<::tyr::formalism::ConjunctiveCondition<T>> start_condition;
    urd::index<::tyr::formalism::ConjunctiveCondition<T>> over_all_condition;
    urd::index<::tyr::formalism::ConditionalEffect<T>> effect;

    data() = default;

    data(urd::index<::tyr::formalism::ConjunctiveCondition<T>> start_condition_,
         urd::index<::tyr::formalism::ConjunctiveCondition<T>> over_all_condition_,
         urd::index<::tyr::formalism::ConditionalEffect<T>> effect_) :
        start_condition(start_condition_),
        over_all_condition(over_all_condition_),
        effect(effect_)
    {
    }

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"start_condition", &data::start_condition>,
                           urd::field<"over_all_condition", &data::over_all_condition>,
                           urd::field<"effect", &data::effect>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

}

#endif
