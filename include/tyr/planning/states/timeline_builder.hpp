// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_
#define TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_builder.hpp"
#include "tyr/planning/states/happening.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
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
    urd::Store<urd::sequence<::tyr::planning::OpenAction>> open;
    urd::builder<::tyr::planning::Frontier, C> frontier;
    ::tyr::planning::TimedLiteralPosition next_timed_literal;
    urd::builder<::tyr::planning::TemporalNetwork, C> network;
    urd::Store<urd::sequence<::tyr::planning::EnabledEffect>> enabled;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Object, C>>> enabled_objects;
    ::tyr::planning::TimedLiteralPosition due_timed_literals_end;

    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// Opens the action `action` a start at `now` starts, within [min_duration, max_duration], and the timed effects its start part enabled (`enabled_effects`,
    /// their objects ranges of `objects`).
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
        disable_if(*this, position, [](const ::tyr::planning::EnabledEffect& /*effect*/) { return true; });
        open.erase(open.begin() + static_cast<std::ptrdiff_t>(position));
    }

    /// Orders the new timepoint `now` of `happening` in its network: epsilon after each frontier timepoint it interferes
    /// with (it reads or writes what a writer wrote, it writes what a reader or an open action over all reads), and not
    /// before the writers that support its over-all conditions (an over-all condition holds from its start on, an open
    /// interval). False if the network becomes inconsistent.
    [[nodiscard]] bool order(const ::tyr::planning::Happening& happening, ::tyr::planning::Timepoint now)
    {
        const auto& reads = happening.reads;
        const auto& effects = happening.effects;
        const auto writes_any = effects.writes_any_variable();

        for (const auto& writer : frontier.writers)
            if ((reads.reads(writer.variable) || effects.writes(writer.variable)) && !after(now, writer.timepoint))
                return false;
        for (const auto& reader : frontier.readers)
            if (effects.writes(reader.variable) && !after(now, reader.timepoint))
                return false;
        for (const auto& protector : frontier.over_all)
            if (effects.writes(protector.variable) && !after(now, protector.timepoint))
                return false;
        for (const auto& end : frontier.invariant_ends)
            if (effects.writes(end.variable) && !network.constrain(now, end.timepoint, ::tyr::formalism::Bound { 0, false }))
                return false;
        for (const auto timepoint : frontier.every_readers)
            if (writes_any && !after(now, timepoint))
                return false;
        for (const auto timepoint : frontier.every_over_all)
            if (writes_any && !after(now, timepoint))
                return false;
        for (const auto& writer : frontier.numeric_writers)
            if ((reads.reads(writer.term) || effects.writes(writer.term)) && !after(now, writer.timepoint))
                return false;
        for (const auto& reader : frontier.numeric_readers)
            if (effects.writes(reader.term) && !after(now, reader.timepoint))
                return false;

        for (const auto& writer : frontier.writers)
            if (happening.over_all.reads(writer.variable) && !network.constrain(now, writer.timepoint, ::tyr::formalism::Bound { 0, false }))
                return false;
        for (const auto& writer : frontier.numeric_writers)
            if (happening.over_all.reads(writer.term) && !network.constrain(now, writer.timepoint, ::tyr::formalism::Bound { 0, false }))
                return false;
        return true;
    }

    /// Orders its open actions by (action, bounds, start's window) and its frontier's lists (Frontier's sort),
    /// `windows` each timepoint's: a canonical order before its timepoints are renumbered.
    void sort(std::span<const ::tyr::planning::Window> windows)
    {
        const auto window = [&](::tyr::planning::Timepoint timepoint) { return windows[timepoint.value]; };
        std::ranges::sort(open,
                          [&](const ::tyr::planning::OpenAction& a, const ::tyr::planning::OpenAction& b)
                          {
                              return std::tuple(a.action, a.min_duration, a.max_duration, window(a.start))
                                     < std::tuple(b.action, b.min_duration, b.max_duration, window(b.start));
                          });
        frontier.sort(windows);
    }

    /// Renumbers the timepoints it refers to (its open actions' starts, its frontier, its enabled effects' starts) by
    /// `kept` (planning::keep), in that order.
    void renumber_timepoints(::tyr::planning::KeptTimepoints& kept)
    {
        for (auto& action : open)
            action.start = ::tyr::planning::keep(kept, action.start);
        frontier.renumber(kept);
        for (auto& effect : enabled)
            effect.start = ::tyr::planning::keep(kept, effect.start);
    }

    /// Orders its enabled effects by (start, effect, objects), their objects laid out in that order (in `objects`, the
    /// caller's scratch).
    void sort_enabled(urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>>& objects)
    {
        // An object as its child holds it: its key (a timeline's objects are interned, never built).
        const auto key = [](const auto& object) { return std::get<urd::index<::tyr::formalism::Object>>(object); };
        std::ranges::sort(enabled,
                          [&](const ::tyr::planning::EnabledEffect& a, const ::tyr::planning::EnabledEffect& b)
                          {
                              if (a.start != b.start || a.effect != b.effect)
                                  return std::pair(a.start, a.effect) < std::pair(b.start, b.effect);
                              return std::ranges::lexicographical_compare(objects_of(*this, a), objects_of(*this, b), {}, key, key);
                          });
        objects.clear();
        for (auto& effect : enabled)
        {
            const auto first = static_cast<std::uint32_t>(objects.size());
            for (const auto& object : objects_of(*this, effect))
                objects.push_back(key(object));
            effect.first = first;
        }
        enabled_objects.assign(objects.begin(), objects.end());
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &builder::open>,
                           urd::field<"frontier", &builder::frontier>,
                           urd::field<"next_timed_literal", &builder::next_timed_literal>,
                           urd::field<"network", &builder::network>,
                           urd::field<"enabled", &builder::enabled>,
                           urd::field<"enabled_objects", &builder::enabled_objects>,
                           urd::field<"due_timed_literals_end", &builder::due_timed_literals_end>> {};
    }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"open_action",
                                            &builder::open_action,
                                            urd::arg<"action">,
                                            urd::arg<"now">,
                                            urd::arg<"min_duration">,
                                            urd::arg<"max_duration">,
                                            urd::arg<"enabled_effects">,
                                            urd::arg<"objects">>,
                              urd::function<"close_action", &builder::close_action, urd::arg<"position">>,
                              urd::function<"order", &builder::order, urd::arg<"happening">, urd::arg<"now">>,
                              urd::function<"sort", &builder::sort, urd::arg<"windows">>,
                              urd::function<"renumber_timepoints", &builder::renumber_timepoints, urd::arg<"kept">>,
                              urd::function<"sort_enabled", &builder::sort_enabled, urd::arg<"objects">>> {};
    }

private:
    /// `now` epsilon after `timepoint` (interfering happenings are separated, PDDL 2.1).
    bool after(::tyr::planning::Timepoint now, ::tyr::planning::Timepoint timepoint)
    { return network.constrain(now, timepoint, ::tyr::formalism::Bound { -::tyr::planning::temporal_epsilon, false }); }
};

}  // namespace urd

namespace tyr::planning
{

/// The enabled timed effects of the open action at position `position` of `parts`: adjacent, as its start appended them
/// (nothing moves them apart: disabling and closing keep the order, sort_enabled orders by start first).
template<typename C>
[[nodiscard]] std::span<const EnabledEffect> enabled_of(const urd::builder<Timeline, C>& parts, std::uint32_t position)
{
    const auto start = parts.open[position].start;
    const auto of_it = [start](const EnabledEffect& effect) { return effect.start == start; };
    const auto first = std::ranges::find_if(parts.enabled, of_it);
    const auto last = std::find_if_not(first, parts.enabled.end(), of_it);
    return std::span<const EnabledEffect>(first, last);
}

/// The objects of the enabled timed effect `effect` (of `parts.enabled`).
template<typename C>
[[nodiscard]] std::span<const urd::child<formalism::Object, C>> objects_of(const urd::builder<Timeline, C>& parts, const EnabledEffect& effect)
{ return std::span(parts.enabled_objects).subspan(effect.first, effect.count); }

/// Disables the enabled timed effects of the open action at position `position` of `parts` that `disabled` names, their
/// objects with them.
template<typename C, std::predicate<const EnabledEffect&> Predicate>
void disable_if(urd::builder<Timeline, C>& parts, std::uint32_t position, Predicate disabled)
{
    const auto start = parts.open[position].start;
    erase_if(parts.enabled, [&](const EnabledEffect& effect) { return effect.start == start && disabled(effect); });
    // The objects of the effects kept, moved down in order (each effect's after the last kept one's).
    auto size = std::uint32_t { 0 };
    for (auto& effect : parts.enabled)
    {
        for (std::uint32_t i = 0; i < effect.count; ++i)
            parts.enabled_objects[size + i] = parts.enabled_objects[effect.first + i];
        effect.first = size;
        size += effect.count;
    }
    parts.enabled_objects.erase(parts.enabled_objects.begin() + static_cast<std::ptrdiff_t>(size), parts.enabled_objects.end());
}

}

#endif
