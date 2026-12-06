// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DURATIVE_ACTION_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_DURATIVE_ACTION_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_builder.hpp"
#include "tyr/formalism/planning/action_variant_builder.hpp"
#include "tyr/formalism/planning/duration_bounds_builder.hpp"
#include "tyr/formalism/planning/durative_action_data.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/timed_effect_builder.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of DurativeAction: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, ::tyr::EnvironmentTag E, typename C>
struct builder<::tyr::formalism::DurativeAction<T, E>, C>
{
    urd::key<::tyr::formalism::DurativeAction<T, E>> index;
    urd::child<::tyr::formalism::Action<T, E>, C> start;
    urd::child<::tyr::formalism::Action<T, E>, C> end;
    urd::builder<::tyr::formalism::DurationBounds<T>, C> start_bounds;
    urd::builder<::tyr::formalism::DurationBounds<T>, C> end_bounds;
    urd::child<::tyr::formalism::ConjunctiveCondition<T>, C> over_all;
    urd::Store<urd::sequence<urd::builder<::tyr::formalism::TimedEffect<T>, C>>> timed_effects;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"start", &builder::start>,
                           urd::field<"end", &builder::end>,
                           urd::field<"start_bounds", &builder::start_bounds>,
                           urd::field<"end_bounds", &builder::end_bounds>,
                           urd::field<"over_all", &builder::over_all>,
                           urd::field<"timed_effects", &builder::timed_effects>> {};
    }
};

}  // namespace urd

#endif
