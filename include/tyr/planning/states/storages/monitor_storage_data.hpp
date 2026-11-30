// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_MONITOR_STORAGE_DATA_HPP_
#define TYR_PLANNING_STATES_STORAGES_MONITOR_STORAGE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/monitor_parts.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{

/// A state's monitors (empty without formulas over the state trajectory and precondition preferences: PDDL 3): the
/// formulas its monitors have left to hold and its precondition preferences' violations, packed (monitor_parts.hpp).
/// Its pool names them by its handle.
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::MonitorStorage<Kind>>
{
    urd::key<::tyr::planning::MonitorStorage<Kind>> index;
    ::tyr::planning::MonitorWords parts;

    data() = default;

    explicit data(::tyr::planning::MonitorWords parts_) : index(), parts(std::move(parts_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"parts", &data::parts>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::MonitorStorage<Kind>> key() const noexcept { return index; }
};

}  // namespace urd

#endif
