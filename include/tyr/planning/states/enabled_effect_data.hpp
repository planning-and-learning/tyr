// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_ENABLED_EFFECT_DATA_HPP_
#define TYR_PLANNING_STATES_ENABLED_EFFECT_DATA_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace urd
{

/// A timed conditional effect of an open durative action whose start part held when it started (and whose over-all part
/// has held since): the effect by its position in the temporal part's timed effects, and the objects of its variables
/// (after the action's). Its open action holds its key (open_action_data.hpp); its end applies it where its end part
/// holds.
template<>
struct data<::tyr::planning::EnabledEffect>
{
    urd::key<::tyr::planning::EnabledEffect> index;
    ::tyr::planning::TimedEffectPosition effect;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> objects;

    data() = default;

    data(::tyr::planning::TimedEffectPosition effect_, urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> objects_) :
        index(),
        effect(effect_),
        objects(std::move(objects_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"effect", &data::effect>, urd::field<"objects", &data::objects>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::EnabledEffect> key() const noexcept { return index; }
};

}  // namespace urd

#endif
