// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_FRONTIER_BUILDER_HPP_
#define TYR_PLANNING_STATES_FRONTIER_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_data.hpp"
#include "tyr/planning/states/happening.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <tuple>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <limits>
#include <urd/elements/concepts.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

}

namespace urd
{

/// A frontier being built (frontier_data.hpp): it orders a new happening in its timeline's network and records it.
template<typename C>
struct builder<::tyr::planning::Frontier, C>
{
    using VariableEntry = ::tyr::planning::VariableEntry;
    using TermEntry = ::tyr::planning::TermEntry;
    using Happening = ::tyr::planning::Happening;
    using Bound = ::tyr::formalism::Bound;
    using Timepoint = ::tyr::planning::Timepoint;
    using Network = builder<::tyr::planning::TemporalNetwork, C>;
    using VariableEntries = urd::built_t<urd::flat_vector<VariableEntry>, C>;
    using TermEntries = urd::built_t<urd::flat_vector<TermEntry>, C>;
    using Timepoints = urd::built_t<urd::flat_vector<Timepoint>, C>;

    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.

    VariableEntries writers;
    VariableEntries readers;
    VariableEntries over_all;
    TermEntries numeric_writers;
    TermEntries numeric_readers;
    Timepoints every_readers;
    Timepoints every_over_all;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// Orders the new timepoint `now` of `happening` in `network`: epsilon after each frontier timepoint it interferes with
    /// (it reads or writes what a writer wrote, it writes what a reader or an open action over all reads), and not before
    /// the writers that support its over-all conditions (an over-all condition holds from its start on, an open interval).
    /// False if the network becomes inconsistent.
    [[nodiscard]] bool order(Network& network, const Happening& happening, Timepoint now) const
    {
        const auto& reads = happening.reads;
        const auto& effects = happening.effects;
        const auto writes_any = effects.writes_any_variable();

        for (const auto& writer : writers)
            if ((reads.reads(writer.variable) || effects.writes(writer.variable)) && !after(network, now, writer.timepoint))
                return false;
        for (const auto& reader : readers)
            if (effects.writes(reader.variable) && !after(network, now, reader.timepoint))
                return false;
        for (const auto& protector : over_all)
            if (effects.writes(protector.variable) && !after(network, now, protector.timepoint))
                return false;
        for (const auto timepoint : every_readers)
            if (writes_any && !after(network, now, timepoint))
                return false;
        for (const auto timepoint : every_over_all)
            if (writes_any && !after(network, now, timepoint))
                return false;
        for (const auto& writer : numeric_writers)
            if ((reads.reads(writer.term) || effects.writes(writer.term)) && !after(network, now, writer.timepoint))
                return false;
        for (const auto& reader : numeric_readers)
            if (effects.writes(reader.term) && !after(network, now, reader.timepoint))
                return false;

        for (const auto& writer : writers)
            if (happening.over_all.reads(writer.variable) && !network.constrain(now, writer.timepoint, Bound { 0, false }))
                return false;
        for (const auto& writer : numeric_writers)
            if (happening.over_all.reads(writer.term) && !network.constrain(now, writer.timepoint, Bound { 0, false }))
                return false;
        return true;
    }

    /// Ends the protection of the open action that started at `start`: its over-all variables are no longer protected.
    void release(Timepoint start)
    {
        erase_if(over_all, [start](const VariableEntry& entry) { return entry.timepoint == start; });
        erase_if(every_over_all, [start](Timepoint timepoint) { return timepoint == start; });
    }

    /// Records `happening` at `now`: the writers and readers of what it writes are replaced by it, and it reads what it reads.
    void record(const Happening& happening, Timepoint now)
    {
        const auto& effects = happening.effects;
        erase_if(writers, [&](const VariableEntry& entry) { return effects.writes(entry.variable); });
        erase_if(readers, [&](const VariableEntry& entry) { return effects.writes(entry.variable); });
        erase_if(numeric_writers, [&](const TermEntry& entry) { return effects.writes(entry.term); });
        erase_if(numeric_readers, [&](const TermEntry& entry) { return effects.writes(entry.term); });
        for (const auto& facts : { &effects.deletes(), &effects.adds() })
            for (const auto fact : *facts)
                writers.push_back(VariableEntry { fact.variable, now });
        for (const auto variable : happening.reads.variables)
            if (!effects.writes(variable))
                readers.push_back(VariableEntry { variable, now });
        if (happening.reads.every_variable)
            every_readers.push_back(now);
        for (const auto& effect : effects.numerics())
            numeric_writers.push_back(TermEntry { effect.fterm, now });
        for (const auto term : happening.reads.terms)
            if (!effects.writes(term))
                numeric_readers.push_back(TermEntry { term, now });
    }

    /// Protects the over-all reads of a start at `now` until its action ends: its FDR variables (every one, for a derived
    /// condition) as over-all readers, its numeric ones as readers (the end reads them again).
    void protect(const Happening& happening, Timepoint now)
    {
        for (const auto variable : happening.over_all.variables)
            over_all.push_back(VariableEntry { variable, now });
        if (happening.over_all.every_variable)
            every_over_all.push_back(now);
        for (const auto term : happening.over_all.terms)
            numeric_readers.push_back(TermEntry { term, now });
    }

    /// Orders each list canonically before its timepoints are renumbered: by variable (or term), then by the timepoint's
    /// window `window(timepoint)` in the network.
    template<typename Window>
    void sort(const Window& window)
    {
        for (auto* entries : { &writers, &readers, &over_all })
            std::ranges::sort(*entries,
                              [&](const VariableEntry& a, const VariableEntry& b)
                              { return std::tuple(a.variable, window(a.timepoint)) < std::tuple(b.variable, window(b.timepoint)); });
        for (auto* entries : { &numeric_writers, &numeric_readers })
            std::ranges::sort(*entries,
                              [&](const TermEntry& a, const TermEntry& b) { return std::tuple(a.term, window(a.timepoint)) < std::tuple(b.term, window(b.timepoint)); });
        for (auto* timepoints : { &every_readers, &every_over_all })
            std::ranges::sort(*timepoints, [&](Timepoint a, Timepoint b) { return window(a) < window(b); });
    }

    /// Renumbers each timepoint it keeps by `keep(timepoint)` (lists in their order; interning sorts them and drops
    /// duplicates: the record's fields are sets).
    template<typename Keep>
    void renumber(Keep& keep)
    {
        for (auto* entries : { &writers, &readers, &over_all })
            for (auto& entry : *entries)
                entry.timepoint = keep(entry.timepoint);
        for (auto* entries : { &numeric_writers, &numeric_readers })
            for (auto& entry : *entries)
                entry.timepoint = keep(entry.timepoint);
        for (auto* timepoints : { &every_readers, &every_over_all })
            for (auto& timepoint : *timepoints)
                timepoint = keep(timepoint);
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"writers", &builder::writers>,
                           urd::field<"readers", &builder::readers>,
                           urd::field<"over_all", &builder::over_all>,
                           urd::field<"numeric_writers", &builder::numeric_writers>,
                           urd::field<"numeric_readers", &builder::numeric_readers>,
                           urd::field<"every_readers", &builder::every_readers>,
                           urd::field<"every_over_all", &builder::every_over_all>> {};
    }

private:
    /// `now` epsilon after `timepoint` (interfering happenings are separated, PDDL 2.1).
    static bool after(Network& network, Timepoint now, Timepoint timepoint)
    { return network.constrain(now, timepoint, ::tyr::formalism::Bound { -::tyr::planning::temporal_epsilon, false }); }

    template<typename Entries, typename Predicate>
    static void erase_if(Entries& entries, const Predicate& predicate)
    {
        const auto removed = std::ranges::remove_if(entries, predicate);
        entries.erase(removed.begin(), removed.end());
    }
};


}  // namespace urd

#endif
