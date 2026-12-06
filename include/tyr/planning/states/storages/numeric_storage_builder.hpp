// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_NUMERIC_STORAGE_BUILDER_HPP_
#define TYR_PLANNING_STATES_STORAGES_NUMERIC_STORAGE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/numeric_storage_data.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <yggdrasil/core/config.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// A state's numeric values being built: a value per function term, NaN where it has none (state_data.hpp).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::NumericStorage<Kind>, C>
{
    urd::key<::tyr::planning::NumericStorage<Kind>> index;
    urd::Store<urd::sequence<ygg::float_t>> values;

    void set(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>> term, ygg::float_t value)
    {
        ::tyr::set(static_cast<ygg::uint_t>(term.value),
                   ygg::FloatTolerance<ygg::float_t>::canonicalize(value),
                   values,
                   std::numeric_limits<ygg::float_t>::quiet_NaN());
    }

    /// Removes the value of `term`: it has none (a value that depends on a duration not fixed yet is its state's temporal
    /// part's).
    void unset(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>> term)
    {
        ::tyr::set(static_cast<ygg::uint_t>(term.value),
                   std::numeric_limits<ygg::float_t>::quiet_NaN(),
                   values,
                   std::numeric_limits<ygg::float_t>::quiet_NaN());
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"values", &builder::values>> {}; }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"set", &builder::set, urd::arg<"index">, urd::arg<"value">>,
                              urd::function<"unset", &builder::unset, urd::arg<"index">>> {};
    }
};

}  // namespace urd

#endif
