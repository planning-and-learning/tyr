// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_FRONTIER_BUILDER_HPP_
#define TYR_PLANNING_STATES_FRONTIER_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_data.hpp"
#include "tyr/planning/states/happening.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <span>
#include <tuple>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

}

namespace urd
{

/// A frontier being built (frontier_data.hpp): it records each happening; its timeline orders a new one after what it
/// interferes with (Timeline's order).
template<typename C>
struct builder<::tyr::planning::Frontier, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::Store<urd::sequence<::tyr::planning::VariableEntry>> writers;
    urd::Store<urd::sequence<::tyr::planning::VariableEntry>> readers;
    urd::Store<urd::sequence<::tyr::planning::VariableEntry>> over_all;
    urd::Store<urd::sequence<::tyr::planning::VariableEntry>> invariant_ends;
    urd::Store<urd::sequence<::tyr::planning::TermEntry>> numeric_writers;
    urd::Store<urd::sequence<::tyr::planning::TermEntry>> numeric_readers;
    urd::Store<urd::sequence<::tyr::planning::Timepoint>> every_readers;
    urd::Store<urd::sequence<::tyr::planning::Timepoint>> every_over_all;

    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// Ends the protection of the open action that started at `start`: its over-all variables are no longer protected.
    void release(::tyr::planning::Timepoint start)
    {
        erase_if(over_all, [start](const ::tyr::planning::VariableEntry& entry) { return entry.timepoint == start; });
        erase_if(every_over_all, [start](::tyr::planning::Timepoint timepoint) { return timepoint == start; });
    }

    /// Records `happening` at `now`: the writers and readers of what it writes are replaced by it, and it reads what it reads.
    void record(const ::tyr::planning::Happening& happening, ::tyr::planning::Timepoint now)
    {
        const auto& effects = happening.effects;
        erase_if(writers, [&](const ::tyr::planning::VariableEntry& entry) { return effects.writes(entry.variable); });
        erase_if(readers, [&](const ::tyr::planning::VariableEntry& entry) { return effects.writes(entry.variable); });
        erase_if(invariant_ends, [&](const ::tyr::planning::VariableEntry& entry) { return effects.writes(entry.variable); });
        erase_if(numeric_writers, [&](const ::tyr::planning::TermEntry& entry) { return effects.writes(entry.term); });
        erase_if(numeric_readers, [&](const ::tyr::planning::TermEntry& entry) { return effects.writes(entry.term); });
        for (const auto& facts : { &effects.deletes(), &effects.adds() })
            for (const auto fact : *facts)
                writers.push_back(::tyr::planning::VariableEntry { fact.variable, now });
        for (const auto variable : happening.reads.variables)
            if (!effects.writes(variable))
                readers.push_back(::tyr::planning::VariableEntry { variable, now });
        if (happening.reads.every_variable)
            every_readers.push_back(now);
        for (const auto& effect : effects.numerics())
            numeric_writers.push_back(::tyr::planning::TermEntry { effect.fterm, now });
        for (const auto term : happening.reads.terms)
            if (!effects.writes(term))
                numeric_readers.push_back(::tyr::planning::TermEntry { term, now });
    }

    /// Records the over-all reads of an end at `now` (its FDR variables): a later writer of one comes no earlier than it.
    void end_invariants(const ::tyr::planning::Happening& happening, ::tyr::planning::Timepoint now)
    {
        for (const auto variable : happening.over_all.variables)
            if (!happening.effects.writes(variable))
                invariant_ends.push_back(::tyr::planning::VariableEntry { variable, now });
    }

    /// Protects the over-all reads of a start at `now` until its action ends: its FDR variables (every one, for a derived
    /// condition) as over-all readers, its numeric ones as readers (the end reads them again).
    void protect(const ::tyr::planning::Happening& happening, ::tyr::planning::Timepoint now)
    {
        for (const auto variable : happening.over_all.variables)
            over_all.push_back(::tyr::planning::VariableEntry { variable, now });
        if (happening.over_all.every_variable)
            every_over_all.push_back(now);
        for (const auto term : happening.over_all.terms)
            numeric_readers.push_back(::tyr::planning::TermEntry { term, now });
    }

    /// Orders each list canonically before its timepoints are renumbered: by variable (or term), then by the timepoint's
    /// window in the network (`windows`, by timepoint).
    void sort(std::span<const ::tyr::planning::Window> windows)
    {
        const auto window = [&](::tyr::planning::Timepoint timepoint) { return windows[timepoint.value]; };
        for (auto* entries : { &writers, &readers, &over_all, &invariant_ends })
            std::ranges::sort(*entries,
                              [&](const ::tyr::planning::VariableEntry& a, const ::tyr::planning::VariableEntry& b)
                              { return std::tuple(a.variable, window(a.timepoint)) < std::tuple(b.variable, window(b.timepoint)); });
        for (auto* entries : { &numeric_writers, &numeric_readers })
            std::ranges::sort(*entries,
                              [&](const ::tyr::planning::TermEntry& a, const ::tyr::planning::TermEntry& b)
                              { return std::tuple(a.term, window(a.timepoint)) < std::tuple(b.term, window(b.timepoint)); });
        for (auto* timepoints : { &every_readers, &every_over_all })
            std::ranges::sort(*timepoints, [&](::tyr::planning::Timepoint a, ::tyr::planning::Timepoint b) { return window(a) < window(b); });
    }

    /// Renumbers each timepoint it keeps by `kept` (planning::keep: lists in their order; interning sorts them and drops
    /// duplicates: the record's fields are sets).
    void renumber(::tyr::planning::KeptTimepoints& kept)
    {
        for (auto* entries : { &writers, &readers, &over_all, &invariant_ends })
            for (auto& entry : *entries)
                entry.timepoint = ::tyr::planning::keep(kept, entry.timepoint);
        for (auto* entries : { &numeric_writers, &numeric_readers })
            for (auto& entry : *entries)
                entry.timepoint = ::tyr::planning::keep(kept, entry.timepoint);
        for (auto* timepoints : { &every_readers, &every_over_all })
            for (auto& timepoint : *timepoints)
                timepoint = ::tyr::planning::keep(kept, timepoint);
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"writers", &builder::writers>,
                           urd::field<"readers", &builder::readers>,
                           urd::field<"over_all", &builder::over_all>,
                           urd::field<"invariant_ends", &builder::invariant_ends>,
                           urd::field<"numeric_writers", &builder::numeric_writers>,
                           urd::field<"numeric_readers", &builder::numeric_readers>,
                           urd::field<"every_readers", &builder::every_readers>,
                           urd::field<"every_over_all", &builder::every_over_all>> {};
    }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"release", &builder::release, urd::arg<"start">>,
                              urd::function<"record", &builder::record, urd::arg<"happening">, urd::arg<"now">>,
                              urd::function<"protect", &builder::protect, urd::arg<"happening">, urd::arg<"now">>,
                              urd::function<"end_invariants", &builder::end_invariants, urd::arg<"happening">, urd::arg<"now">>,
                              urd::function<"sort", &builder::sort, urd::arg<"windows">>,
                              urd::function<"renumber", &builder::renumber, urd::arg<"kept">>> {};
    }

private:
    template<typename Entries, typename Predicate>
    static void erase_if(Entries& entries, const Predicate& predicate)
    {
        const auto removed = std::ranges::remove_if(entries, predicate);
        entries.erase(removed.begin(), removed.end());
    }
};

}  // namespace urd

#endif
