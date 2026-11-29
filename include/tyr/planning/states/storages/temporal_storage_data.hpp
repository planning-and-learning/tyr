// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_TEMPORAL_STORAGE_DATA_HPP_
#define TYR_PLANNING_STATES_STORAGES_TEMPORAL_STORAGE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{

/// A state's temporal part (empty without durative actions or timed initial literals): its open durative actions, the
/// roles of its frontier timepoints, the timed initial literals that happened, and the temporal network over its frontier,
/// packed (temporal_parts.hpp). Its pool names them by its handle.
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::TemporalStorage<Kind>>
{
    urd::key<::tyr::planning::TemporalStorage<Kind>> index;
    ::tyr::planning::TemporalWords parts;

    data() = default;

    explicit data(::tyr::planning::TemporalWords parts_) : index(), parts(std::move(parts_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"parts", &data::parts>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::TemporalStorage<Kind>> key() const noexcept { return index; }
};

}  // namespace urd

#endif
