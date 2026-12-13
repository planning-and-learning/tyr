// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_
#define TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_builder.hpp"
#include "tyr/planning/states/happening.hpp"
#include "tyr/planning/states/enabled_effect_builder.hpp"
#include "tyr/planning/states/open_action_builder.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <tuple>
#include <urd/elements/child.hpp>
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
    urd::Store<urd::sequence<urd::child<::tyr::planning::OpenAction, C>>> open;
    urd::builder<::tyr::planning::Frontier, C> frontier;
    ::tyr::planning::TimedLiteralPosition next_timed_literal;
    urd::builder<::tyr::planning::TemporalNetwork, C> network;
    ::tyr::planning::TimedLiteralPosition due_timed_literals_end;

    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// Closes the open action at position `position`, its enabled timed effects with it.
    void close_action(std::uint32_t position) { open.erase(open.begin() + static_cast<std::ptrdiff_t>(position)); }

    /// Orders the new timepoint `now` of `happening` in its network: epsilon after each frontier timepoint it interferes
    /// with (it reads or writes what a writer wrote, it writes what a reader reads) and after the start of each open action
    /// whose over-all condition reads what it writes, and not before the writers that support its over-all conditions (an
    /// over-all condition holds from its start on, an open interval). False if the network becomes inconsistent.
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
        for (const auto& held : open)
        {
            const auto& protector = urd::built(held);
            const auto writes_protected = (protector.protects_every && writes_any)
                                          || std::ranges::any_of(protector.over_all,
                                                             [&](const auto& variable)
                                                             { return effects.writes(std::get<::tyr::planning::ProtectedVariable>(variable)); });
            if (writes_protected && !after(now, protector.start))
                return false;
        }
        for (const auto& end : frontier.invariant_ends)
            if (effects.writes(end.variable) && !network.constrain(now, end.timepoint, ::tyr::formalism::Bound { 0, false }))
                return false;
        for (const auto timepoint : frontier.every_readers)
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

    /// Orders its open actions by (action, bounds, start's window), each one's enabled effects by (effect, objects), and
    /// its frontier's lists (Frontier's sort), `windows` each timepoint's: a canonical order before its timepoints are
    /// renumbered.
    void sort(std::span<const ::tyr::planning::Window> windows)
    {
        using OpenActionChild = urd::child<::tyr::planning::OpenAction, C>;
        using EnabledEffectChild = urd::child<::tyr::planning::EnabledEffect, C>;
        const auto window = [&](::tyr::planning::Timepoint timepoint) { return windows[timepoint.value]; };
        std::ranges::sort(open,
                          [&](const OpenActionChild& held_a, const OpenActionChild& held_b)
                          {
                              const auto& a = urd::built(held_a);
                              const auto& b = urd::built(held_b);
                              const auto action_a = std::get<::tyr::planning::ActionRowKey>(a.action);
                              const auto action_b = std::get<::tyr::planning::ActionRowKey>(b.action);
                              return std::tuple(action_a, a.min_duration, a.max_duration, window(a.start))
                                     < std::tuple(action_b, b.min_duration, b.max_duration, window(b.start));
                          });
        // An object as its child holds it: its key (a timeline's objects are interned, never built).
        const auto key = [](const auto& object) { return std::get<urd::index<::tyr::formalism::Object>>(object); };
        for (auto& opened : open)
            std::ranges::sort(urd::built(opened).enabled,
                              [&](const EnabledEffectChild& held_a, const EnabledEffectChild& held_b)
                              {
                                  const auto& a = urd::built(held_a);
                                  const auto& b = urd::built(held_b);
                                  if (a.effect != b.effect)
                                      return a.effect < b.effect;
                                  return std::ranges::lexicographical_compare(a.objects, b.objects, {}, key, key);
                              });
        frontier.sort(windows);
    }

    /// Renumbers the timepoints it refers to (its open actions' starts, then its frontier's) by `kept` (planning::keep).
    void renumber_timepoints(::tyr::planning::KeptTimepoints& kept)
    {
        for (auto& action : open)
            urd::built(action).start = ::tyr::planning::keep(kept, urd::built(action).start);
        frontier.renumber(kept);
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &builder::open>,
                           urd::field<"frontier", &builder::frontier>,
                           urd::field<"next_timed_literal", &builder::next_timed_literal>,
                           urd::field<"network", &builder::network>,
                           urd::field<"due_timed_literals_end", &builder::due_timed_literals_end>> {};
    }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"close_action", &builder::close_action, urd::arg<"position">>,
                              urd::function<"order", &builder::order, urd::arg<"happening">, urd::arg<"now">>,
                              urd::function<"sort", &builder::sort, urd::arg<"windows">>,
                              urd::function<"renumber_timepoints", &builder::renumber_timepoints, urd::arg<"kept">>> {};
    }

private:
    /// `now` epsilon after `timepoint` (interfering happenings are separated, PDDL 2.1).
    bool after(::tyr::planning::Timepoint now, ::tyr::planning::Timepoint timepoint)
    { return network.constrain(now, timepoint, ::tyr::formalism::Bound { -::tyr::planning::temporal_epsilon, false }); }
};

}  // namespace urd

namespace tyr::planning
{

using OpenActionChild = urd::child<OpenAction, StateSymbolRepository>;
/// An open action or an enabled timed effect as a timeline read (TimelineBuilderView) gives it: its key's view or its
/// builder's, whichever its child holds.
using OpenActionChildView = urd::child_view<OpenAction, StateSymbolRepository, urd::key<OpenAction>>;
using EnabledEffectChildView = urd::child_view<EnabledEffect, StateSymbolRepository, urd::key<EnabledEffect>>;

/// The key of the action binding of `open`, as a timeline read gives it: a start opens an action by its interned binding
/// (std::logic_error on a built one).
ActionRowKey action_key(const OpenActionChildView& open);

/// What the open actions of a timeline read through C, and their enabled timed effects, are drawn from: a builder storage
/// that checks them out (a state repository's builders()).
template<typename Pool, typename C>
concept OpenActionSource = urd::ChecksOutBuilders<Pool, OpenAction, C> && urd::ChecksOutBuilders<Pool, EnabledEffect, C>;

/// Opens in `timeline` the action `action` a start at `now` starts, within [min_duration, max_duration], with the timed
/// effects its start part enabled (`enabled`), protecting the FDR variables its over-all condition reads (`over_all`'s)
/// until it ends. Its builders drawn from `source`.
template<typename C, OpenActionSource<C> Source>
void open_action(urd::builder<Timeline, C>& timeline,
                 Source& source,
                 ActionRowKey action,
                 Timepoint now,
                 formalism::Bound min_duration,
                 formalism::Bound max_duration,
                 std::span<const urd::builder<EnabledEffect, C>> enabled,
                 const Reads& over_all)
{
    auto& opened = urd::builder_of(timeline.open.emplace_back(), source);
    opened.index = {};
    opened.action = action;
    opened.start = now;
    opened.min_duration = min_duration;
    opened.max_duration = max_duration;
    opened.enabled.clear();
    for (const auto& effect : enabled)
    {
        auto& added = urd::builder_of(opened.enabled.emplace_back(), source);
        added.index = {};
        added.effect = effect.effect;
        added.objects.assign(effect.objects.begin(), effect.objects.end());
    }
    // Its protected variables a set (sorted, unique), as its record keeps them.
    opened.over_all.clear();
    for (const auto variable : over_all.variables)
        opened.over_all.emplace_back(variable);
    const auto key = [](const auto& variable) { return std::get<ProtectedVariable>(variable); };
    std::ranges::sort(opened.over_all, {}, key);
    const auto duplicates = std::ranges::unique(opened.over_all, {}, key);
    opened.over_all.erase(duplicates.begin(), duplicates.end());
    opened.protects_every = over_all.every_variable;
}

/// Every open action of `timeline` built, its enabled timed effects too: a stored one (its key) built from its record,
/// read through `context`, into a builder drawn from `source`. A timeline builder holds its open actions built: the
/// stepper and its readers take them as builders (urd::built).
template<typename C, OpenActionSource<C> Source>
void build_open_actions(urd::builder<Timeline, C>& timeline, const C& context, Source& source)
{
    for (auto& held : timeline.open)
    {
        if (const auto* key = std::get_if<typename urd::child<OpenAction, C>::key_type>(&held))
        {
            const auto stored = *key;
            urd::build_from(context.view(stored), urd::builder_of(held, source));
        }
        for (auto& effect : urd::built(held).enabled)
            if (const auto* key = std::get_if<typename urd::child<EnabledEffect, C>::key_type>(&effect))
            {
                const auto stored = *key;
                urd::build_from(context.view(stored), urd::builder_of(effect, source));
            }
    }
}


/// Every child of `timeline` built (its open actions and their enabled timed effects, its network's rows): a stored one
/// built from its record, read through `context`, into a builder drawn from `source` (so that it no longer names a record
/// of `context`: a timeline moved to another repository).
template<typename C, typename Source>
    requires OpenActionSource<Source, C> && TemporalNetworkRowSource<Source, C>
void build(urd::builder<Timeline, C>& timeline, const C& context, Source& source)
{
    build(timeline.network, context, source);
    build_open_actions(timeline, context, source);
}

/// Every built child of `timeline` interned into `context` (its record scratched from `storage`), held as its key: its
/// open actions (their enabled timed effects first) and its network's rows.
template<typename C, typename Storage>
    requires requires(C& context, urd::builder<OpenAction, C>& open, urd::builder<TemporalNetworkRow, C>& row, Storage& storage) {
        context.insert(open, storage);
        context.insert(row, storage);
    }
void intern(urd::builder<Timeline, C>& timeline, C& context, Storage& storage)
{
    for (auto& held : timeline.open)
        if (std::holds_alternative<urd::built_child<OpenAction, C>>(held))
        {
            const auto key = context.insert(urd::built(held), storage).first.index();
            held.template emplace<typename urd::child<OpenAction, C>::key_type>(key);
        }
    intern(timeline.network, context, storage);
}

}

#endif
