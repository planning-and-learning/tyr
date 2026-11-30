// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_MONITOR_PARTS_HPP_
#define TYR_PLANNING_STATES_MONITOR_PARTS_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"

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
/// with the anchors of its operators that have one, `anchors_count` of the Monitors' anchors from `anchors_first` in the
/// order the operators occur in it (MonitorProgram: 0 an operator as written, 1 an instance of it, k >= 2 a window
/// anchored at the temporal network's anchor k), of the binding of its quantifiers `count` objects of
/// the Monitors' objects from `first` (a tracked binding), or, `tracked` 0, the formula
/// every binding not tracked has (the monitor's alone where it quantifies nothing). An entry is kept only where its
/// formula differs from what it would be otherwise: a tracked binding's from its monitor's default, the default from
/// the monitor's initial formula.
struct MonitorEntry
{
    MonitorPosition monitor;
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

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<MonitorEntry>(); }
};

/// How often the plan reaching a state violated a precondition preference (by its position among the task's
/// preferences): counted at each application that violated it (each binding of a universal one).
struct PreferenceCount
{
    PreferencePosition preference;
    std::uint32_t count = 0;

    friend bool operator==(const PreferenceCount&, const PreferenceCount&) = default;

    static constexpr std::string_view name = "PreferenceCount";

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"preference", &PreferenceCount::preference>, urd::field<"count", &PreferenceCount::count>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<PreferenceCount>(); }
};

}

#endif
