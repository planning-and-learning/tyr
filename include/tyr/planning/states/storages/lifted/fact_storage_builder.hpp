// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_LIFTED_FACT_STORAGE_BUILDER_HPP_
#define TYR_PLANNING_STATES_STORAGES_LIFTED_FACT_STORAGE_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/fact_storage_data.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <cassert>
#include <climits>
#include <cstddef>
#include <ranges>
#include <tuple>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A lifted state's fluent facts being built: a bit per (binary) fluent variable (state_data.hpp).
template<typename C>
struct builder<::tyr::planning::FactStorage<::tyr::LiftedTag>, C>
{
    urd::key<::tyr::planning::FactStorage<::tyr::LiftedTag>> index;
    urd::built_t<::tyr::planning::StateBitWords, C> indices;

    void set(urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>> fact)
    {
        assert(fact.value.value < 2);  // Lifted fluent variables are binary.
        const auto variable = static_cast<ygg::uint_t>(fact.variable.value);
        if (fact.value != ::tyr::formalism::FDRValue::none())
            indices.insert(variable);
        else
            indices.erase(variable);
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"indices", &builder::indices>> {}; }

    static constexpr auto functions() noexcept { return urd::Functions<urd::function<"set", &builder::set, urd::arg<"fact">>> {}; }
};

}  // namespace urd

#endif
