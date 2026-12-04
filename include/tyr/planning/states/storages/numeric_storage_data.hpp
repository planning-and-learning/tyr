// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_NUMERIC_STORAGE_DATA_HPP_
#define TYR_PLANNING_STATES_STORAGES_NUMERIC_STORAGE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/policies/config.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <type_traits>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A state's numeric values: a value per function term, NaN where it has none. Its pool packs them and names them by
/// its handle.
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::NumericStorage<Kind>>
{
    urd::key<::tyr::planning::NumericStorage<Kind>> index;
    urd::flat_vector<ygg::float_t> values;

    data() = default;

    explicit data(urd::flat_vector<ygg::float_t> values_) : index(), values(std::move(values_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"values", &data::values>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::NumericStorage<Kind>> key() const noexcept { return index; }
};

}  // namespace urd

#endif
