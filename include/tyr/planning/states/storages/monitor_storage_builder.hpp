// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_MONITOR_STORAGE_BUILDER_HPP_
#define TYR_PLANNING_STATES_STORAGES_MONITOR_STORAGE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/monitor_parts.hpp"
#include "tyr/planning/states/storages/monitor_storage_data.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <cstdint>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <utility>

namespace urd
{

/// A state's monitors are built as their parts, the words a record holds read into them (in place: buffers kept).
template<typename C>
struct built_form<::tyr::planning::MonitorWords, C>
{
    using type = ::tyr::planning::MonitorParts;

    static void assign(const ::tyr::planning::MonitorWords& packed, type& into) { ::tyr::planning::unpack_monitors(packed, into); }
};

/// A state's monitors being built: its parts, unpacked (its record holds their words, monitor_storage_data.hpp).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::MonitorStorage<Kind>, C>
{
    urd::key<::tyr::planning::MonitorStorage<Kind>> index;
    urd::built_t<::tyr::planning::MonitorWords, C> parts;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"parts", &builder::parts>> {}; }
};

}  // namespace urd

#endif
