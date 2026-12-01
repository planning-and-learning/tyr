// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_
#define TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_builder.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_data.hpp"
#include "tyr/planning/states/renumbering.hpp"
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
    urd::built_t<urd::flat_vector<::tyr::planning::DurationVariable>, C> durations;
    urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C> nodes;
    urd::built_t<urd::flat_vector<::tyr::planning::SymbolicValue>, C> values;
    urd::built_t<urd::flat_vector<::tyr::planning::SymbolicConstraint>, C> constraints;
    urd::built_t<urd::flat_optional<::tyr::planning::SymbolicNodePosition>, C> pending_total_cost;
    urd::built_t<urd::flat_vector<::tyr::planning::EnabledEffect>, C> enabled;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Object>>, C> enabled_objects;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    builder() { clear(); }

    /// Whether it has none of its parts: its network the origin alone, nothing else (a classical state's, and a temporal
    /// one's before anything happened).
    [[nodiscard]] bool empty() const noexcept { return next_timed_literal == ::tyr::planning::TimedLiteralPosition(0) && network.size() <= 1 && open.empty() && frontier.empty() && !extended(); }

    /// Whether it has durations, expressions over them or enabled timed effects (most temporal states have none).
    [[nodiscard]] bool extended() const noexcept
    {
        return !durations.empty() || !nodes.empty() || !values.empty() || !constraints.empty() || pending_total_cost.has_value() || !enabled.empty()
               || !enabled_objects.empty();
    }

    /// Whether a value or a constraint depends on a duration not fixed yet: then the solver checks the state.
    [[nodiscard]] bool symbolic() const noexcept { return !values.empty() || !constraints.empty(); }

    /// Back to the empty timeline; buffers kept.
    void clear()
    {
        index = {};
        open.clear();
        frontier.clear();
        next_timed_literal = ::tyr::planning::TimedLiteralPosition(0);
        network.clear();
        durations.clear();
        nodes.clear();
        values.clear();
        constraints.clear();
        pending_total_cost.reset();
        enabled.clear();
        enabled_objects.clear();
    }

    /// Opens the action `action` a start at `now` starts, within [min_duration, max_duration]: its duration, and the
    /// timed effects its start part enabled (`enabled_effects`, their objects ranges of `objects`).
    void open_action(::tyr::planning::ActionRowKey action,
                     ::tyr::planning::Timepoint now,
                     ::tyr::formalism::Bound min_duration,
                     ::tyr::formalism::Bound max_duration,
                     std::span<const ::tyr::planning::EnabledEffect> enabled_effects,
                     std::span<const urd::index<::tyr::formalism::Object>> objects)
    {
        const auto duration = ::tyr::planning::DurationPosition(static_cast<::tyr::planning::DurationPosition::value_type>(durations.size()));
        durations.push_back(::tyr::planning::DurationVariable { now, ::tyr::planning::open_end });
        open.push_back(::tyr::planning::OpenAction { action, now, min_duration, max_duration, duration });
        for (const auto& effect : enabled_effects)
        {
            const auto first = static_cast<std::uint32_t>(enabled_objects.size());
            for (std::uint32_t i = 0; i < effect.count; ++i)
                enabled_objects.push_back(objects[effect.first + i]);
            enabled.push_back(::tyr::planning::EnabledEffect { now, effect.effect, first, effect.count });
        }
    }

    /// Closes the open action at position `position`, ended at `now`: its duration ends, its enabled timed effects go.
    void close_action(std::uint32_t position, ::tyr::planning::Timepoint now)
    {
        const auto& action = open[position];
        durations[action.duration.value].end = now;
        const auto start = action.start;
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

    /// Renumbers the timepoints it refers to (its open actions' starts, its frontier, its durations' ends, its enabled
    /// effects' starts) by `keep(t)`, in that order.
    template<typename Keep>
    void renumber_timepoints(Keep& keep)
    {
        for (auto& action : open)
            action.start = keep(action.start);
        frontier.renumber(keep);
        for (auto& duration : durations)
        {
            duration.start = keep(duration.start);
            if (duration.end != ::tyr::planning::open_end)
                duration.end = keep(duration.end);
        }
        for (auto& effect : enabled)
            effect.start = keep(effect.start);
    }

    /// Keeps the durations its open actions and its symbolic values and constraints read, and the expression nodes these
    /// read (each distinct node once), numbered in the order they are first read: the open actions' durations, then the
    /// values (by function term), the pending part of total-cost, then the constraints (each distinct one once). Its
    /// lists drawn from `buffers` (ygg::Buffers).
    template<typename Buffers>
    void compact_symbolic(Buffers& buffers)
    {
        auto kept_durations = buffers.template draw<::tyr::planning::Renumbering<::tyr::planning::DurationPosition>>();
        kept_durations->assign(durations.size());
        const auto keep_duration = [&](::tyr::planning::DurationPosition duration) { return kept_durations->keep(duration); };
        for (auto& action : open)
            action.duration = keep_duration(action.duration);

        auto node_map = buffers.template draw<urd::Store<urd::sequence<::tyr::planning::SymbolicNodePosition>>>();
        auto kept_nodes = buffers.template draw<::tyr::planning::SymbolicNodes>();
        node_map->assign(nodes.size(), ::tyr::planning::unassigned_node);
        // The new position of a node it keeps, its operands first: an equal node kept already.
        const auto copy_node = [&](::tyr::planning::SymbolicNodePosition node)
        { return ::tyr::planning::import_expression(nodes, node, *kept_nodes, 0, std::span<::tyr::planning::SymbolicNodePosition>(*node_map), keep_duration); };
        for (auto& value : values)
            value.node = copy_node(value.node);
        if (pending_total_cost.has_value())
            pending_total_cost = copy_node(*pending_total_cost);
        auto kept = std::size_t { 0 };
        for (std::size_t i = 0; i < constraints.size(); ++i)
        {
            auto constraint = constraints[i];
            constraint.left = copy_node(constraint.left);
            constraint.right = copy_node(constraint.right);
            const auto earlier = std::span<const ::tyr::planning::SymbolicConstraint>(constraints).first(kept);
            if (std::ranges::find(earlier, constraint) == earlier.end())
                constraints[kept++] = constraint;
        }
        constraints.resize(kept);
        nodes.swap(*kept_nodes);
        auto kept_variables = buffers.template draw<urd::Store<urd::sequence<::tyr::planning::DurationVariable>>>();
        for (const auto old : kept_durations->kept)
            kept_variables->push_back(durations[old.value]);
        durations.assign(kept_variables->begin(), kept_variables->end());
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

    /// The open action whose duration is `variable` (one still running); none where none is.
    [[nodiscard]] const ::tyr::planning::OpenAction* open_of(::tyr::planning::DurationPosition variable) const;

    /// A duration's value where its bounds fix it: its open action's (equal, not strict), or, once its action ended, the
    /// network's between its start and end.
    [[nodiscard]] std::optional<ygg::float_t> fixed_duration(::tyr::planning::DurationPosition variable) const;

    /// Folds its constraints that read at most one duration linearly into its bounds (a running duration's open
    /// action's, an ended one's network between its start and end: exact) and drops those decided; false if that makes it
    /// inconsistent. What remains (nonlinear, or over several durations) is the solver's.
    [[nodiscard]] bool fold_constraints();

    /// Makes its expressions read the durations its bounds fix as their numbers (substitute): a node is then a number
    /// exactly where every duration it reads is fixed.
    void fold_fixed_durations();

    /// Moves total-cost's pending part into `total_cost` (the accumulator of the successor whose timeline it is) where it
    /// is a number.
    void settle_pending_total_cost(ygg::float_t& total_cost);

private:
    /// Bounds the duration `variable` by `comparator value` (formalism::bounds_of; not !=): its open action's bounds
    /// while it runs, the network between its start and end once it ended. False if inconsistent.
    [[nodiscard]] bool bound_duration(::tyr::planning::DurationPosition variable, ::tyr::formalism::BooleanOperatorKind comparator, ygg::float_t value);

public:
    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &builder::open>,
                           urd::field<"frontier", &builder::frontier>,
                           urd::field<"next_timed_literal", &builder::next_timed_literal>,
                           urd::field<"network", &builder::network>,
                           urd::field<"durations", &builder::durations>,
                           urd::field<"nodes", &builder::nodes>,
                           urd::field<"values", &builder::values>,
                           urd::field<"constraints", &builder::constraints>,
                           urd::field<"pending_total_cost", &builder::pending_total_cost>,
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
