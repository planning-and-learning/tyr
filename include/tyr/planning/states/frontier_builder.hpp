// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_FRONTIER_BUILDER_HPP_
#define TYR_PLANNING_STATES_FRONTIER_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_data.hpp"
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

/// The variable a derived condition reads: every one (derived atoms follow from any fluent).
inline constexpr std::uint32_t every_variable = std::numeric_limits<std::uint32_t>::max();

/// What a happening reads and writes: FDR variables and fluent function terms. Over-all variables (a start's) become
/// protected until the action ends. Pooled: clear() keeps the buffers.
struct Happening
{
    urd::Store<urd::sequence<std::uint32_t>> reads;
    urd::Store<urd::sequence<std::uint32_t>> numeric_reads;
    urd::Store<urd::sequence<std::uint32_t>> over_all;
    urd::Store<urd::sequence<std::uint32_t>> numeric_over_all;
    urd::Store<urd::sequence<std::uint32_t>> writes;
    urd::Store<urd::sequence<std::uint32_t>> numeric_writes;

    void clear()
    {
        reads.clear();
        numeric_reads.clear();
        over_all.clear();
        numeric_over_all.clear();
        writes.clear();
        numeric_writes.clear();
    }
};

}

namespace urd
{

/// A frontier being built (frontier_data.hpp): it orders a new happening in its timeline's network and records it.
template<typename C>
struct builder<::tyr::planning::Frontier, C>
{
    using FrontierEntry = ::tyr::planning::FrontierEntry;
    using Happening = ::tyr::planning::Happening;
    using Bound = ::tyr::formalism::Bound;
    using Timepoint = ::tyr::planning::Timepoint;
    using Network = builder<::tyr::planning::TemporalNetwork, C>;
    using Entries = urd::built_t<urd::flat_vector<FrontierEntry>, C>;

    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.

    Entries writers;
    Entries readers;
    Entries over_all;
    Entries numeric_writers;
    Entries numeric_readers;
    Entries anchors;
    /// The latest happening, where the states follow in time; the origin otherwise.
    ::tyr::planning::Timepoint latest;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    builder() { clear(); }

    [[nodiscard]] bool empty() const noexcept
    {
        return writers.empty() && readers.empty() && over_all.empty() && numeric_writers.empty() && numeric_readers.empty() && anchors.empty()
               && latest == Timepoint(0);
    }

    void clear()
    {
        writers.clear();
        readers.clear();
        over_all.clear();
        numeric_writers.clear();
        numeric_readers.clear();
        anchors.clear();
        latest = Timepoint(0);
    }

    /// Orders the new timepoint `now` of `happening` in `network`: epsilon after each frontier timepoint it interferes with
    /// (it reads or writes what a writer wrote, it writes what a reader or an open action over all reads), and not before
    /// the writers that support its over-all conditions (an over-all condition holds from its start on, an open interval).
    /// False if the network becomes inconsistent.
    [[nodiscard]] bool order(Network& network, const Happening& happening, Timepoint now) const
    {
        const auto reads_every = contains(happening.reads, ::tyr::planning::every_variable);
        const auto writes_any = !happening.writes.empty();
        const auto writes = [&](std::uint32_t variable) { return variable == ::tyr::planning::every_variable ? writes_any : contains(happening.writes, variable); };

        for (const auto& writer : writers)
            if (reads_every || contains(happening.reads, writer.variable) || contains(happening.writes, writer.variable))
                if (!after(network, now, writer.timepoint))
                    return false;
        for (const auto& reader : readers)
            if (writes(reader.variable) && !after(network, now, reader.timepoint))
                return false;
        for (const auto& protector : over_all)
            if (writes(protector.variable) && !after(network, now, protector.timepoint))
                return false;
        for (const auto& writer : numeric_writers)
            if (contains(happening.numeric_reads, writer.variable) || contains(happening.numeric_writes, writer.variable))
                if (!after(network, now, writer.timepoint))
                    return false;
        for (const auto& reader : numeric_readers)
            if (contains(happening.numeric_writes, reader.variable) && !after(network, now, reader.timepoint))
                return false;

        for (const auto& writer : writers)
            if (contains(happening.over_all, ::tyr::planning::every_variable) || contains(happening.over_all, writer.variable))
                if (!network.constrain(now, writer.timepoint, ::tyr::formalism::Bound { 0, false }))
                    return false;
        for (const auto& writer : numeric_writers)
            if (contains(happening.numeric_over_all, writer.variable) && !network.constrain(now, writer.timepoint, ::tyr::formalism::Bound { 0, false }))
                return false;
        return true;
    }

    /// Orders `now` after the latest happening (the states follow in time), or at its time where `simultaneous` (then the
    /// state before it is no state of the trajectory: PDDL 3 reads one state per time). False if inconsistent.
    [[nodiscard]] bool follow(Network& network, Timepoint now, bool simultaneous) const
    {
        if (simultaneous)
            return network.constrain_between(latest, now, ::tyr::formalism::Bound { 0, false }, ::tyr::formalism::Bound { 0, false });
        return network.constrain(now, latest, ::tyr::formalism::Bound { 0, true });
    }

    /// Ends the protection of the open action that started at `start`: its over-all variables are no longer protected.
    void release(Timepoint start)
    {
        erase_if(over_all, [start](const FrontierEntry& entry) { return entry.timepoint == start; });
    }

    /// Records `happening` at `now`: the writers and readers of what it writes are replaced by it, and it reads what it reads.
    void record(const Happening& happening, Timepoint now)
    {
        erase_if(writers, [&](const FrontierEntry& entry) { return contains(happening.writes, entry.variable); });
        erase_if(readers, [&](const FrontierEntry& entry) { return contains(happening.writes, entry.variable); });
        erase_if(numeric_writers, [&](const FrontierEntry& entry) { return contains(happening.numeric_writes, entry.variable); });
        erase_if(numeric_readers, [&](const FrontierEntry& entry) { return contains(happening.numeric_writes, entry.variable); });
        for (const auto variable : happening.writes)
            writers.push_back(FrontierEntry { variable, now });
        for (const auto variable : happening.reads)
            if (!contains(happening.writes, variable))
                readers.push_back(FrontierEntry { variable, now });
        for (const auto term : happening.numeric_writes)
            numeric_writers.push_back(FrontierEntry { term, now });
        for (const auto term : happening.numeric_reads)
            if (!contains(happening.numeric_writes, term))
                numeric_readers.push_back(FrontierEntry { term, now });
    }

    /// Protects the over-all variables of a start at `now` until its action ends: its FDR variables as over-all readers, its
    /// numeric ones as readers (the end reads them again).
    void protect(const Happening& happening, Timepoint now)
    {
        for (const auto variable : happening.over_all)
            over_all.push_back(FrontierEntry { variable, now });
        for (const auto term : happening.numeric_over_all)
            numeric_readers.push_back(FrontierEntry { term, now });
    }

    /// Orders each list canonically before its timepoints are renumbered: by variable, then by the timepoint's window
    /// `window(timepoint)` in the network.
    template<typename Window>
    void sort(const Window& window)
    {
        for (auto* entries : lists())
            std::ranges::sort(*entries,
                              [&](const FrontierEntry& a, const FrontierEntry& b)
                              { return std::tuple(a.variable, window(a.timepoint)) < std::tuple(b.variable, window(b.timepoint)); });
    }

    /// Renumbers each timepoint it keeps by `keep(timepoint)` (lists in their order, then the latest), then drops duplicates.
    template<typename Keep>
    void renumber(Keep& keep)
    {
        for (auto* entries : lists())
            for (auto& entry : *entries)
                entry.timepoint = keep(entry.timepoint);
        latest = keep(latest);
        for (auto* entries : lists())
        {
            std::ranges::sort(*entries);
            entries->erase(std::ranges::unique(*entries).begin(), entries->end());
        }
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"writers", &builder::writers>,
                           urd::field<"readers", &builder::readers>,
                           urd::field<"over_all", &builder::over_all>,
                           urd::field<"numeric_writers", &builder::numeric_writers>,
                           urd::field<"numeric_readers", &builder::numeric_readers>,
                           urd::field<"anchors", &builder::anchors>,
                           urd::field<"latest", &builder::latest>> {};
    }

private:
    template<typename Values>
    static bool contains(const Values& values, std::uint32_t value)
    { return std::ranges::find(values, value) != std::ranges::end(values); }

    /// `now` epsilon after `timepoint` (interfering happenings are separated, PDDL 2.1).
    static bool after(Network& network, Timepoint now, Timepoint timepoint)
    { return network.constrain(now, timepoint, ::tyr::formalism::Bound { -::tyr::planning::temporal_epsilon, false }); }

    template<typename Predicate>
    static void erase_if(Entries& entries, const Predicate& predicate)
    {
        const auto removed = std::ranges::remove_if(entries, predicate);
        entries.erase(removed.begin(), removed.end());
    }

    /// The lists in their canonical order (as they are numbered and packed).
    std::array<Entries*, 6> lists() noexcept { return { &writers, &readers, &over_all, &numeric_writers, &numeric_readers, &anchors }; }
};


}  // namespace urd

#endif
