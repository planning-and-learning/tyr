// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_MONITOR_PARTS_HPP_
#define TYR_PLANNING_STATES_STORAGES_MONITOR_PARTS_HPP_

#include "tyr/planning/states/storages/words.hpp"
#include "tyr/formalism/declarations.hpp"

#include <boost/mp11/algorithm.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/format.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning
{

/// The state of one monitor of a task's formulas over the state trajectory (MonitorProgram): the formula `formula` (a
/// constraint record of the program's: the formula left to hold from the state on, its past operators' memory in it)
/// with the anchors of its operators that have one, `anchors_count` of MonitorParts::anchors from `anchors_first` in the
/// order the operators occur in it (MonitorProgram: 0 an operator as written, 1 an instance of it, k >= 2 a window
/// anchored at the temporal network's anchor k), of the binding of its quantifiers `count` objects of
/// MonitorParts::objects from `first` (a tracked binding), or, `tracked` 0, the formula
/// every binding not tracked has (the monitor's alone where it quantifies nothing). An entry is kept only where its
/// formula differs from what it would be otherwise: a tracked binding's from its monitor's default, the default from
/// the monitor's initial formula.
struct MonitorEntry
{
    std::uint32_t monitor = 0;
    std::uint32_t tracked = 0;
    formalism::Constraint formula;
    std::uint32_t anchors_first = 0;
    std::uint32_t anchors_count = 0;
    std::uint32_t first = 0;
    std::uint32_t count = 0;

    friend bool operator==(const MonitorEntry&, const MonitorEntry&) = default;

    static constexpr std::string_view name = "MonitorEntry";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"monitor", &MonitorEntry::monitor>,
                           urd::field<"tracked", &MonitorEntry::tracked>,
                           urd::field<"formula", &MonitorEntry::formula>,
                           urd::field<"anchors_first", &MonitorEntry::anchors_first>,
                           urd::field<"anchors_count", &MonitorEntry::anchors_count>,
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
/// monitor, then binding), the objects of their bindings, the anchors of their formulas, and the precondition preferences' violations so far (by
/// preference, none zero). A task without formulas over the state trajectory and without precondition preferences has
/// them empty in every state. Canonical: two states with equal facts, values and temporal parts are the same state iff
/// these are equal.
struct MonitorParts
{
    urd::Store<urd::sequence<MonitorEntry>> entries;
    urd::Store<urd::sequence<std::uint32_t>> objects;
    urd::Store<urd::sequence<std::uint32_t>> anchors;
    urd::Store<urd::sequence<PreferenceCount>> counts;

    [[nodiscard]] bool empty() const noexcept { return entries.empty() && counts.empty(); }

    void clear()
    {
        if (empty() && objects.empty() && anchors.empty())
            return;
        entries.clear();
        objects.clear();
        anchors.clear();
        counts.clear();
    }

    friend bool operator==(const MonitorParts& lhs, const MonitorParts& rhs)
    { return lhs.entries == rhs.entries && lhs.objects == rhs.objects && lhs.anchors == rhs.anchors && lhs.counts == rhs.counts; }

    static constexpr std::string_view name = "MonitorParts";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"entries", &MonitorParts::entries>,
                           urd::field<"objects", &MonitorParts::objects>,
                           urd::field<"anchors", &MonitorParts::anchors>,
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

/// A formula over the state trajectory packs as its record's alternative and index.
template<>
struct Packing<formalism::Constraint>
{
    template<typename Words>
    static void pack(const formalism::Constraint& formula, Words& words)
    {
        words.push_back(formula.index());
        words.push_back(visit([](const auto& index) -> std::uint64_t { return index.value; }, formula));
    }

    static void unpack(WordReader& reader, formalism::Constraint& formula)
    {
        const auto alternative = reader.next();
        const auto value = reader.next();
        // The alternative the words name, by one fold over the alternatives.
        [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
        {
            static_cast<void>(
                ((alternative == I && (formula = formalism::Constraint(urd::index<boost::mp11::mp_at_c<formalism::ConstraintTypes, I>>(value)), true)) || ...));
        }(std::make_index_sequence<boost::mp11::mp_size<formalism::ConstraintTypes>::value> {});
    }
};

/// Writes the packed words of `parts` into `words` (appended): its fields in order (Packing); none for empty parts.
template<typename Words>
void pack_monitors(const MonitorParts& parts, Words& words)
{
    if (!parts.empty())
        pack_words(parts, words);
}

/// Reads a record's packed words back into `parts`.
inline void unpack_monitors(const MonitorWords& packed, MonitorParts& parts)
{
    parts.clear();
    if (packed.words.empty())
        return;
    auto reader = WordReader { std::span<const std::uint64_t>(packed.words.data(), packed.words.size()) };
    unpack_words(reader, parts);
}

inline MonitorWords& MonitorWords::operator=(const MonitorParts& parts)
{
    words.clear();
    pack_monitors(parts, words);
    return *this;
}

}

#endif
