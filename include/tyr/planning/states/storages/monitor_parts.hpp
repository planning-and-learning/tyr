// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_MONITOR_PARTS_HPP_
#define TYR_PLANNING_STATES_STORAGES_MONITOR_PARTS_HPP_

#include <cstdint>
#include <span>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/format.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// The state of one monitor of a task's formulas over the state trajectory (MonitorProgram): the formula `formula` (of
/// the program's pool: the formula left to hold from the state on, its past operators' memory in it) of the binding of
/// its quantifiers `count` objects of MonitorParts::objects from `first` (a tracked binding), or, `tracked` 0, the formula
/// every binding not tracked has (the monitor's alone where it quantifies nothing). An entry is kept only where its
/// formula differs from what it would be otherwise: a tracked binding's from its monitor's default, the default from
/// the monitor's initial formula.
struct MonitorEntry
{
    std::uint32_t monitor = 0;
    std::uint32_t tracked = 0;
    std::uint32_t formula = 0;
    std::uint32_t first = 0;
    std::uint32_t count = 0;

    friend bool operator==(const MonitorEntry&, const MonitorEntry&) = default;

    static constexpr std::string_view name = "MonitorEntry";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"monitor", &MonitorEntry::monitor>,
                           urd::field<"tracked", &MonitorEntry::tracked>,
                           urd::field<"formula", &MonitorEntry::formula>,
                           urd::field<"first", &MonitorEntry::first>,
                           urd::field<"count", &MonitorEntry::count>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// How often the plan reaching a state violated a precondition preference (by its position among the task's
/// preferences): counted at each application that violated it (each binding of a universal one).
struct PreferenceCount
{
    std::uint32_t preference = 0;
    std::uint32_t count = 0;

    friend bool operator==(const PreferenceCount&, const PreferenceCount&) = default;

    static constexpr std::string_view name = "PreferenceCount";

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"preference", &PreferenceCount::preference>, urd::field<"count", &PreferenceCount::count>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A state's monitors, unpacked (its builder's form): the entries of its monitors that left their initial formula (by
/// monitor, then binding), the objects of their bindings, and the precondition preferences' violations so far (by
/// preference, none zero). A task without formulas over the state trajectory and without precondition preferences has
/// them empty in every state. Canonical: two states with equal facts, values and temporal parts are the same state iff
/// these are equal.
struct MonitorParts
{
    urd::Store<urd::sequence<MonitorEntry>> entries;
    urd::Store<urd::sequence<std::uint32_t>> objects;
    urd::Store<urd::sequence<PreferenceCount>> counts;

    [[nodiscard]] bool empty() const noexcept { return entries.empty() && counts.empty(); }

    void clear()
    {
        if (empty() && objects.empty())
            return;
        entries.clear();
        objects.clear();
        counts.clear();
    }

    friend bool operator==(const MonitorParts& lhs, const MonitorParts& rhs)
    { return lhs.entries == rhs.entries && lhs.objects == rhs.objects && lhs.counts == rhs.counts; }

    static constexpr std::string_view name = "MonitorParts";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"entries", &MonitorParts::entries>,
                           urd::field<"objects", &MonitorParts::objects>,
                           urd::field<"counts", &MonitorParts::counts>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A state's monitors as its record holds them: one canonical sequence of words (the counts, the entries, the objects,
/// the preference counts), so that equal parts pack to equal words; no word for empty parts.
struct MonitorWords
{
    urd::flat_vector<std::uint64_t> words;

    /// Packs built parts (a builder's, written into its record: urd's AssignsBuilt).
    MonitorWords& operator=(const MonitorParts& parts);

    static constexpr std::string_view name = "MonitorWords";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"words", &MonitorWords::words>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::Members<&MonitorWords::words> {}; }
};

/// Writes the packed words of `parts` into `words` (appended): none for empty parts.
template<typename Words>
void pack_monitors(const MonitorParts& parts, Words& words)
{
    if (parts.empty())
        return;
    words.push_back(parts.entries.size());
    words.push_back(parts.objects.size());
    words.push_back(parts.counts.size());
    for (const auto& entry : parts.entries)
    {
        words.push_back(entry.monitor);
        words.push_back(entry.tracked);
        words.push_back(entry.formula);
        words.push_back(entry.first);
        words.push_back(entry.count);
    }
    for (const auto object : parts.objects)
        words.push_back(object);
    for (const auto& count : parts.counts)
    {
        words.push_back(count.preference);
        words.push_back(count.count);
    }
}

/// Reads a record's packed words back into `parts`.
inline void unpack_monitors(const MonitorWords& packed, MonitorParts& parts)
{
    const auto words = std::span<const std::uint64_t>(packed.words.data(), packed.words.size());
    parts.clear();
    if (words.empty())
        return;
    auto at = std::size_t { 0 };
    const auto next = [&] { return static_cast<std::uint32_t>(words[at++]); };
    const auto entry_count = next();
    const auto object_count = next();
    const auto count_count = next();
    for (std::uint32_t i = 0; i < entry_count; ++i)
    {
        auto entry = MonitorEntry();
        entry.monitor = next();
        entry.tracked = next();
        entry.formula = next();
        entry.first = next();
        entry.count = next();
        parts.entries.push_back(entry);
    }
    for (std::uint32_t i = 0; i < object_count; ++i)
        parts.objects.push_back(next());
    for (std::uint32_t i = 0; i < count_count; ++i)
    {
        auto count = PreferenceCount();
        count.preference = next();
        count.count = next();
        parts.counts.push_back(count);
    }
}

inline MonitorWords& MonitorWords::operator=(const MonitorParts& parts)
{
    words.clear();
    pack_monitors(parts, words);
    return *this;
}

}

#endif
