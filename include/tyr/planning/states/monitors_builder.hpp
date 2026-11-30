// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_MONITORS_BUILDER_HPP_
#define TYR_PLANNING_STATES_MONITORS_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/monitor_parts.hpp"
#include "tyr/planning/states/monitors_data.hpp"

#include <cstdint>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// Monitors being built (monitors_data.hpp): what a successor's monitors are stepped into.
template<typename C>
struct builder<::tyr::planning::Monitors, C>
{
    urd::key<::tyr::planning::Monitors> index;
    urd::built_t<urd::flat_vector<::tyr::planning::MonitorEntry>, C> entries;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Object>>, C> objects;
    urd::built_t<urd::flat_vector<::tyr::planning::Anchor>, C> anchors;
    urd::built_t<urd::flat_vector<::tyr::planning::PreferenceCount>, C> counts;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"entries", &builder::entries>,
                           urd::field<"objects", &builder::objects>,
                           urd::field<"anchors", &builder::anchors>,
                           urd::field<"counts", &builder::counts>> {};
    }
};

/// A state's monitors are built as their builder, held in place by the state's builder as its storages are (a state builder is
/// always unpacked), read through the repository its record is in (urd::record_context: the state symbol repository).
template<typename C>
struct built_form<key<::tyr::planning::Monitors>, C>
{
    using type = builder<::tyr::planning::Monitors, record_context_t<::tyr::planning::Monitors, C>>;
};

}  // namespace urd

#endif
