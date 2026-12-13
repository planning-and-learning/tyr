// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_OPEN_ACTION_DATA_HPP_
#define TYR_PLANNING_STATES_OPEN_ACTION_DATA_HPP_

#include "tyr/formalism/bound.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/enabled_effect_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace urd
{

/// A durative action started and not ended: its binding, the timepoint of its start, the bounds of its duration
/// (evaluated at its start; each strict where a duration constraint with < or > gave it), the timed effects its start
/// enabled, and what it protects until it ends: the FDR variables its over-all condition reads (every one, for a derived
/// condition), which a later writer comes epsilon after its start. Its timeline holds its key (timeline_data.hpp).
template<>
struct data<::tyr::planning::OpenAction>
{
    urd::key<::tyr::planning::OpenAction> index;
    ::tyr::planning::ActionRowKey action;
    ::tyr::planning::Timepoint start;
    ::tyr::formalism::Bound min_duration = ::tyr::formalism::Bound { 0, false };
    ::tyr::formalism::Bound max_duration = ::tyr::formalism::unbounded;
    urd::Store<urd::sequence<urd::key<::tyr::planning::EnabledEffect>>, urd::flat> enabled;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>>>, urd::flat> over_all;
    bool protects_every = false;

    data() = default;

    data(::tyr::planning::ActionRowKey action_,
         ::tyr::planning::Timepoint start_,
         ::tyr::formalism::Bound min_duration_,
         ::tyr::formalism::Bound max_duration_,
         urd::Store<urd::sequence<urd::key<::tyr::planning::EnabledEffect>>, urd::flat> enabled_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>>>, urd::flat> over_all_,
         bool protects_every_) :
        index(),
        action(action_),
        start(start_),
        min_duration(min_duration_),
        max_duration(max_duration_),
        enabled(std::move(enabled_)),
        over_all(std::move(over_all_)),
        protects_every(protects_every_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"action", &data::action>,
                           urd::field<"start", &data::start>,
                           urd::field<"min_duration", &data::min_duration>,
                           urd::field<"max_duration", &data::max_duration>,
                           urd::field<"enabled", &data::enabled>,
                           urd::field<"over_all", &data::over_all, urd::sorted, urd::unique>,
                           urd::field<"protects_every", &data::protects_every>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::OpenAction> key() const noexcept { return index; }
};

}  // namespace urd

#endif
