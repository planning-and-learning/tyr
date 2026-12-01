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
#include <urd/elements/index.hpp>
#include <urd/format.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning
{

/// The state of one monitor of a task's formulas over the state trajectory (a formalism::Monitor of a task of kind Kind,
/// MonitorProgram): the formula `formula` (a constraint record of the program's: the formula left to hold from the state
/// on, its past operators' memory in it) with the anchors of its operators that have one, in the order the operators
/// occur in it (MonitorProgram: 0 an operator as written, 1 an instance of it, k >= 2 a window anchored at the temporal
/// network's anchor k), of the binding of its quantifiers `binding` (a tracked binding), or, `tracked` 0, the formula
/// every binding not tracked has (the monitor's alone where it quantifies nothing, as a ground one). An entry is kept only
/// where its formula differs from what it would be otherwise: a tracked binding's from its monitor's default, the default
/// from the monitor's formula.
template<TaskKind Kind>
struct MonitorEntry
{
    urd::index<formalism::Monitor<Kind>> monitor;
    std::uint32_t tracked = 0;
    formalism::Constraint<Kind> formula;
    urd::flat_vector<Anchor> anchors;
    urd::flat_vector<urd::index<formalism::Object>> binding;

    friend bool operator==(const MonitorEntry&, const MonitorEntry&) = default;

    static constexpr std::string_view name = "MonitorEntry";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"monitor", &MonitorEntry::monitor>,
                           urd::field<"tracked", &MonitorEntry::tracked>,
                           urd::field<"formula", &MonitorEntry::formula>,
                           urd::field<"anchors", &MonitorEntry::anchors>,
                           urd::field<"binding", &MonitorEntry::binding>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<MonitorEntry>(); }
};

/// How often the plan reaching a state violated a precondition preference: counted at each application that violated it
/// (each binding of a universal one).
struct PreferenceCount
{
    urd::index<formalism::Preference> preference;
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
