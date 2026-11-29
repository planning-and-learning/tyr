// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_ANALYSIS_VARIABLE_DOMAIN_HPP_
#define TYR_FORMALISM_ANALYSIS_VARIABLE_DOMAIN_HPP_

#include "tyr/formalism/declarations.hpp"

#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::analysis
{

struct VariableDomain
{
    urd::Store<urd::sequence<urd::index<formalism::Object>>> objects;

    static constexpr std::string_view name = "VariableDomain";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"objects", &VariableDomain::objects>> {}; }
};

using VariableDomainList = urd::Store<urd::sequence<VariableDomain>>;

}

#endif
