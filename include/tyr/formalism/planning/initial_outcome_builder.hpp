// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INITIAL_OUTCOME_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_INITIAL_OUTCOME_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/initial_outcome_data.hpp"
#include "tyr/formalism/planning/initial_outcome_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of InitialOutcome: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::InitialOutcome, C>
{
    urd::key<::tyr::formalism::InitialOutcome> index;
    urd::built_t<ygg::uint_t, C> choice;
    urd::built_t<ygg::float_t, C> probability;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, C> literals;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, C> fterm_values;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"choice", &builder::choice>,
                           urd::field<"probability", &builder::probability>,
                           urd::field<"literals", &builder::literals>,
                           urd::field<"fterm_values", &builder::fterm_values>> {};
    }
};

}  // namespace urd

#endif
