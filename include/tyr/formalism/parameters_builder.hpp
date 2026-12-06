// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PARAMETERS_BUILDER_HPP_
#define TYR_FORMALISM_PARAMETERS_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/parameters_data.hpp"
#include "tyr/formalism/parameters_view.hpp"
#include "tyr/formalism/variable_builder.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of Parameters: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::Parameters, C>
{
    urd::key<::tyr::formalism::Parameters> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Variable, C>>> variables;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"variables", &builder::variables>> {}; }
};

}  // namespace urd

#endif
