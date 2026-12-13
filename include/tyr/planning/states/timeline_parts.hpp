// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_PARTS_HPP_
#define TYR_PLANNING_STATES_TIMELINE_PARTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/bound.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/declarations.hpp"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/maps/ordered_map.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/repr/values/sparse_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>

// The values a timeline's record lists (timeline_data.hpp): plain values, each read and compared by its fields.

namespace tyr::planning
{

/// The separation of interfering happenings (PDDL 2.1's epsilon), and how far inside a strict bound a schedule chooses a
/// time (earliest_time).
inline constexpr ygg::float_t temporal_epsilon = static_cast<ygg::float_t>(0.001);

/// The first future literal in time order. Network bounds may have been rounded when interned.
template<typename TimedLiterals>
[[nodiscard]] TimedLiteralPosition due_timed_literals_end(TimedLiterals literals, TimedLiteralPosition from, ygg::float_t time)
{
    while (from.value < literals.size() && formalism::FloatCmp<ygg::float_t>::le(literals[from.value].time(), time))
        ++from.value;
    return from;
}

/// The time a stored temporal network's origin stands for: the total-time of the node that holds its state once no
/// timed literal is ahead (`next` past the task's `timed_literals`), so that states equal but for a shift in time are
/// one state (the node holds when, as it holds the cost); 0 while one is ahead, as it happens at a fixed time.
[[nodiscard]] inline ygg::float_t origin_time(TimedLiteralPosition next, std::size_t timed_literals, ygg::float_t total_time) noexcept
{ return next.value < timed_literals ? ygg::float_t { 0 } : total_time; }

/// What a timepoint of the frontier is to a variable (or a term): its last writer, a reader since, or the end of an
/// action that read it over all (an over-all condition holds up to its end: a later writer comes no earlier than it).
enum class FrontierRole : std::uint8_t
{
    Writer,
    Reader,
    InvariantEnd,
};

constexpr std::string_view to_string(FrontierRole role)
{
    switch (role)
    {
        case FrontierRole::Writer:
            return "writer";
        case FrontierRole::Reader:
            return "reader";
        case FrontierRole::InvariantEnd:
            return "invariant_end";
    }
    throw std::invalid_argument("invalid FrontierRole");
}

/// A timepoint of the frontier of an FDR variable, and what it is to it. A frontier lists them by variable: the run of
/// a variable is its frontier (its writer, its readers since, its over-all ends).
struct VariableEntry
{
    urd::index<formalism::FDRVariable<formalism::FluentTag>> variable;
    FrontierRole role {};
    Timepoint timepoint;

    friend bool operator==(const VariableEntry&, const VariableEntry&) = default;
    friend auto operator<=>(const VariableEntry&, const VariableEntry&) = default;

    static constexpr std::string_view name = "VariableEntry";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variable", &VariableEntry::variable>,
                           urd::field<"role", &VariableEntry::role>,
                           urd::field<"timepoint", &VariableEntry::timepoint>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<VariableEntry>(); }
};

/// A timepoint of the frontier of a fluent function term, and what it is to it (its last writer, or a reader since). A
/// frontier lists them by term.
struct TermEntry
{
    urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> term;
    FrontierRole role {};
    Timepoint timepoint;

    friend bool operator==(const TermEntry&, const TermEntry&) = default;
    friend auto operator<=>(const TermEntry&, const TermEntry&) = default;

    static constexpr std::string_view name = "TermEntry";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"term", &TermEntry::term>, urd::field<"role", &TermEntry::role>, urd::field<"timepoint", &TermEntry::timepoint>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<TermEntry>(); }
};

/// The key of an action binding (a row of its action).
using ActionRowKey = urd::key<formalism::ActionVariant<LiftedTag>, ygg::Row<formalism::ActionVariant<LiftedTag>>>;

/// A timepoint's window in its network: its earliest and its latest time (TemporalNetwork::earliest, latest), by which
/// a timeline orders what it lists canonically before its timepoints are renumbered.
using Window = std::pair<formalism::Bound, formalism::Bound>;

/// The timepoints a projection keeps, each with its new number, in the order they are first kept.
using KeptTimepoints = urd::Store<urd::map<Timepoint, Timepoint>, urd::dense, urd::insertion_ordered>;

/// `timepoint`'s new number in `kept`: the next one where it is kept for the first time.
inline Timepoint keep(KeptTimepoints& kept, Timepoint timepoint)
{ return kept.try_emplace(timepoint, Timepoint(static_cast<Timepoint::value_type>(kept.size()))).first->second; }

}

#endif
