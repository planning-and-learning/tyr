// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_MONITORS_DATA_HPP_
#define TYR_PLANNING_STATES_MONITORS_DATA_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/monitor_parts.hpp"

#include <cstdint>
#include <utility>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// A state's monitors as its state symbol repository stores them: the entries of its monitors that left their initial
/// formula (in the order of their monitors, then by binding; each with its anchors and binding), and the precondition preferences' violations
/// so far (by preference, none zero). Empty in every state of a task without formulas over the
/// state trajectory and without precondition preferences (its repository's empty_monitors()).
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::Monitors<Kind>>
{
    urd::key<::tyr::planning::Monitors<Kind>> index;
    urd::flat_vector<::tyr::planning::MonitorEntry<Kind>> entries;
    urd::flat_vector<::tyr::planning::PreferenceCount> counts;

    data() = default;

    explicit data(urd::flat_vector<::tyr::planning::MonitorEntry<Kind>> entries_, urd::flat_vector<::tyr::planning::PreferenceCount> counts_) :
        index(),
        entries(std::move(entries_)),
        counts(std::move(counts_))
    {
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"entries", &data::entries>, urd::field<"counts", &data::counts>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Monitors<Kind>> key() const noexcept { return index; }
};

}  // namespace urd

#endif
