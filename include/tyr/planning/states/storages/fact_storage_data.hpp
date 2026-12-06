// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_FACT_STORAGE_DATA_HPP_
#define TYR_PLANNING_STATES_STORAGES_FACT_STORAGE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/policies/config.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <type_traits>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A ground state's fluent facts: a value per FDR variable. Its pool packs them bitwise (by its storage policy) and names
/// them by its handle, its key (urd::compressed_form).
template<>
struct data<::tyr::planning::FactStorage<::tyr::GroundTag>>
{
    urd::key<::tyr::planning::FactStorage<::tyr::GroundTag>> index;
    urd::Store<urd::sequence<ygg::uint_t>, urd::flat> values;

    data() = default;

    explicit data(urd::Store<urd::sequence<ygg::uint_t>, urd::flat> values_) : index(), values(std::move(values_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"values", &data::values>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::FactStorage<::tyr::GroundTag>> key() const noexcept { return index; }
};

/// A lifted state's fluent facts: a bit per (binary) fluent variable, as words. Its pool packs them and names them by
/// its handle.
template<>
struct data<::tyr::planning::FactStorage<::tyr::LiftedTag>>
{
    urd::key<::tyr::planning::FactStorage<::tyr::LiftedTag>> index;
    ::tyr::planning::StateBitWords indices;

    data() = default;

    explicit data(::tyr::planning::StateBitWords indices_) : index(), indices(std::move(indices_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"indices", &data::indices>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::FactStorage<::tyr::LiftedTag>> key() const noexcept { return index; }
};

}  // namespace urd

#endif
