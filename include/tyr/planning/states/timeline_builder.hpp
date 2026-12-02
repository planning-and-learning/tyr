// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_
#define TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_builder.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <utility>
#include <variant>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A timeline being built (timeline_data.hpp): what the stepper writes a successor's into, read through the state symbol
/// repository, which interns it.
template<typename C>
struct builder<::tyr::planning::Timeline, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::key<::tyr::planning::Timeline> index;
    urd::built_t<urd::flat_vector<::tyr::planning::OpenAction>, C> open;
    urd::built_t<urd::data<::tyr::planning::Frontier>, C> frontier;
    urd::built_t<::tyr::planning::TimedLiteralPosition, C> next_timed_literal;
    urd::built_t<urd::data<::tyr::planning::TemporalNetwork>, C> network;
    urd::built_t<urd::flat_vector<::tyr::planning::EnabledEffect>, C> enabled;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Object>>, C> enabled_objects;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// Opens the action `action` a start at `now` starts, within [min_duration, max_duration], and the timed effects its start part enabled (`enabled_effects`, their objects ranges of `objects`).
    void open_action(::tyr::planning::ActionRowKey action,
                     ::tyr::planning::Timepoint now,
                     ::tyr::formalism::Bound min_duration,
                     ::tyr::formalism::Bound max_duration,
                     std::span<const ::tyr::planning::EnabledEffect> enabled_effects,
                     std::span<const urd::index<::tyr::formalism::Object>> objects)
    {
        open.push_back(::tyr::planning::OpenAction { action, now, min_duration, max_duration });
        for (const auto& effect : enabled_effects)
        {
            const auto first = static_cast<std::uint32_t>(enabled_objects.size());
            for (std::uint32_t i = 0; i < effect.count; ++i)
                enabled_objects.push_back(objects[effect.first + i]);
            enabled.push_back(::tyr::planning::EnabledEffect { now, effect.effect, first, effect.count });
        }
    }

    /// Closes the open action at position `position`: its enabled timed effects go.
    void close_action(std::uint32_t position)
    {
        const auto start = open[position].start;
        const auto ended = std::ranges::remove_if(enabled, [&](const ::tyr::planning::EnabledEffect& effect) { return effect.start == start; });
        enabled.erase(ended.begin(), ended.end());
        open.erase(open.begin() + static_cast<std::ptrdiff_t>(position));
    }

    /// Orders its open actions by (action, bounds, start's window) and its frontier's lists (Frontier::sort), `window(t)`
    /// a timepoint's: a canonical order before its timepoints are renumbered.
    template<typename Window>
    void sort(const Window& window)
    {
        std::ranges::sort(open,
                          [&](const ::tyr::planning::OpenAction& a, const ::tyr::planning::OpenAction& b)
                          {
                              return std::tuple(a.action, a.min_duration, a.max_duration, window(a.start))
                                     < std::tuple(b.action, b.min_duration, b.max_duration, window(b.start));
                          });
        frontier.sort(window);
    }

    /// Renumbers the timepoints it refers to (its open actions' starts, its frontier, its enabled effects' starts) by
    /// `keep(t)`, in that order.
    template<typename Keep>
    void renumber_timepoints(Keep& keep)
    {
        for (auto& action : open)
            action.start = keep(action.start);
        frontier.renumber(keep);
        for (auto& effect : enabled)
            effect.start = keep(effect.start);
    }

    /// Orders its enabled effects by (start, effect, objects), their objects laid out in that order (a list of `buffers`).
    template<typename Buffers>
    void sort_enabled(Buffers& buffers)
    {
        const auto objects_of = [&](const ::tyr::planning::EnabledEffect& effect) { return std::span(enabled_objects).subspan(effect.first, effect.count); };
        // An object as its child holds it: its key (a timeline's objects are interned, never built).
        const auto key = [](const auto& object) { return std::get<urd::index<::tyr::formalism::Object>>(object); };
        std::ranges::sort(enabled,
                          [&](const ::tyr::planning::EnabledEffect& a, const ::tyr::planning::EnabledEffect& b)
                          {
                              if (a.start != b.start || a.effect != b.effect)
                                  return std::pair(a.start, a.effect) < std::pair(b.start, b.effect);
                              return std::ranges::lexicographical_compare(objects_of(a), objects_of(b), {}, key, key);
                          });
        auto objects = buffers.template draw<urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>>>();
        for (auto& effect : enabled)
        {
            const auto first = static_cast<std::uint32_t>(objects->size());
            for (const auto& object : objects_of(effect))
                objects->push_back(key(object));
            effect.first = first;
        }
        enabled_objects.assign(objects->begin(), objects->end());
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &builder::open>,
                           urd::field<"frontier", &builder::frontier>,
                           urd::field<"next_timed_literal", &builder::next_timed_literal>,
                           urd::field<"network", &builder::network>,
                           urd::field<"enabled", &builder::enabled>,
                           urd::field<"enabled_objects", &builder::enabled_objects>> {};
    }
};

/// A state's timeline is built as its builder, held in place by the state's builder as its storages are (a state builder is
/// always unpacked), read through the repository its record is in (urd::record_context: the state symbol repository).
template<typename C>
struct built_form<key<::tyr::planning::Timeline>, C>
{
    using type = builder<::tyr::planning::Timeline, record_context_t<::tyr::planning::Timeline, C>>;
};

}  // namespace urd

#endif
