// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_OPEN_ACTION_BUILDER_HPP_
#define TYR_PLANNING_STATES_OPEN_ACTION_BUILDER_HPP_

#include "tyr/formalism/bound.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/enabled_effect_builder.hpp"
#include "tyr/planning/states/open_action_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <urd/elements/child.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// An open action being built (open_action_data.hpp).
template<typename C>
struct builder<::tyr::planning::OpenAction, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::key<::tyr::planning::OpenAction> index;
    urd::child<ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>, C> action;
    ::tyr::planning::Timepoint start;
    ::tyr::formalism::Bound min_duration = ::tyr::formalism::Bound { 0, false };
    ::tyr::formalism::Bound max_duration = ::tyr::formalism::unbounded;
    urd::Store<urd::sequence<urd::child<::tyr::planning::EnabledEffect, C>>> enabled;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>, C>>> over_all;
    bool protects_every = false;

    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"action", &builder::action>,
                           urd::field<"start", &builder::start>,
                           urd::field<"min_duration", &builder::min_duration>,
                           urd::field<"max_duration", &builder::max_duration>,
                           urd::field<"enabled", &builder::enabled>,
                           urd::field<"over_all", &builder::over_all>,
                           urd::field<"protects_every", &builder::protects_every>> {};
    }
};

}  // namespace urd

#endif
