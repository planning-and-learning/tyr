// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_ENABLED_EFFECT_BUILDER_HPP_
#define TYR_PLANNING_STATES_ENABLED_EFFECT_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/enabled_effect_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <urd/elements/child.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// An enabled timed effect being built (enabled_effect_data.hpp).
template<typename C>
struct builder<::tyr::planning::EnabledEffect, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::key<::tyr::planning::EnabledEffect> index;
    ::tyr::planning::TimedEffectPosition effect;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Object, C>>> objects;

    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"effect", &builder::effect>, urd::field<"objects", &builder::objects>> {}; }
};

}  // namespace urd

#endif
