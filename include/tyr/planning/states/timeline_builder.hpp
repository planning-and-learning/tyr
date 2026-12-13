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
        using ::tyr::planning::FrontierRole;
        const auto& reads = happening.reads;
        const auto& effects = happening.effects;
        const auto not_before = [&](::tyr::planning::Timepoint timepoint) { return network.constrain(now, timepoint, ::tyr::formalism::Bound { 0, false }); };

        // What it writes: after the variable's whole frontier (no earlier than an end that read it over all).
        for (const auto variable : effects.written_variables())
            for (const auto& entry : frontier.of_variable(variable))
                if (!(entry.role == FrontierRole::InvariantEnd ? not_before(entry.timepoint) : after(now, entry.timepoint)))
                    return false;
        for (const auto term : effects.written_terms())
            for (const auto& entry : frontier.of_term(term))
                if (!after(now, entry.timepoint))
                    return false;
        // What it reads: after its writer.
        const auto after_writer = [&](const auto& entries)
        { return std::ranges::all_of(entries, [&](const auto& entry) { return entry.role != FrontierRole::Writer || after(now, entry.timepoint); }); };
        if (reads.every_variable)
        {
            if (!after_writer(frontier.variables))
                return false;
        }
        else
        {
            for (const auto variable : reads.variables)
                if (!after_writer(frontier.of_variable(variable)))
                    return false;
        }
        for (const auto term : reads.terms)
            if (!after_writer(frontier.of_term(term)))
                return false;
        // What it reads over all: no earlier than its writer (an over-all condition holds from its start on, an open
        // interval).
        const auto not_before_writer = [&](const auto& entries)
        { return std::ranges::all_of(entries, [&](const auto& entry) { return entry.role != FrontierRole::Writer || not_before(entry.timepoint); }); };
        if (happening.over_all.every_variable)
        {
            if (!not_before_writer(frontier.variables))
                return false;
        }
        else
        {
            for (const auto variable : happening.over_all.variables)
                if (!not_before_writer(frontier.of_variable(variable)))
                    return false;
        }
        for (const auto term : happening.over_all.terms)
            if (!not_before_writer(frontier.of_term(term)))
                return false;
        // What it writes and an open action protects, or every reader of every variable reads: after its start, after them.
        const auto writes_any = effects.writes_any_variable();
        for (const auto& held : open)
        {
            const auto& protector = urd::built(held);
            const auto writes_protected = (protector.protects_every && writes_any)
                                          || std::ranges::any_of(protector.over_all, [&](const auto& variable) { return effects.writes(urd::held_key(variable)); });
            if (writes_protected && !after(now, protector.start))
                return false;
        }
        if (writes_any)
            for (const auto timepoint : frontier.every_readers)
                if (!after(now, timepoint))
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
                              return std::tuple(urd::held_key(a.action), a.min_duration, a.max_duration, window(a.start))
                                     < std::tuple(urd::held_key(b.action), b.min_duration, b.max_duration, window(b.start));
                          });
        // An object as its child holds it: its key (a timeline's objects are interned, never built).
        const auto key = [](const auto& object) { return urd::held_key(object); };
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

/// An open action or an enabled timed effect as a timeline read (TimelineBuilderView) gives it: its key's view or its
/// builder's, whichever its child holds.
using OpenActionChildView = urd::child_view<OpenAction, StateSymbolRepository, urd::key<OpenAction>>;
using EnabledEffectChildView = urd::child_view<EnabledEffect, StateSymbolRepository, urd::key<EnabledEffect>>;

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
    opened.over_all.assign(over_all.variables.begin(), over_all.variables.end());  // a set, as its record keeps them
    opened.protects_every = over_all.every_variable;
}

/// Every child of `timeline` built (its open actions and their enabled timed effects, its network's rows): a stored one
/// built from its record, read through `context`, into a builder drawn from `source`. The stepper builds a timeline so
/// before it steps it, and so does a move of a timeline to another repository.
template<typename C, typename Source>
    requires OpenActionSource<Source, C> && TemporalNetworkRowSource<Source, C>
void build(urd::builder<Timeline, C>& timeline, const C& context, Source& source)
{
    urd::build_children(std::span(timeline.open), context, source);
    for (auto& held : timeline.open)
        urd::build_children(std::span(urd::built(held).enabled), context, source);
    build(timeline.network, context, source);
}

/// Every built child of `timeline` interned into `context` (its record scratched from `storage`), held as its key: its
/// open actions (each its enabled timed effects first) and its network's rows.
template<typename C, typename Storage>
void intern(urd::builder<Timeline, C>& timeline, C& context, Storage& storage)
{
    urd::intern_children(std::span(timeline.open), context, storage);
    intern(timeline.network, context, storage);
}

}

#endif
