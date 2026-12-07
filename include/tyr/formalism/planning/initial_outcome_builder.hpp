// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INITIAL_OUTCOME_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_INITIAL_OUTCOME_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/initial_outcome_data.hpp"
#include "tyr/formalism/planning/initial_outcome_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of InitialOutcome: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::InitialOutcome, C>
{
    urd::key<::tyr::formalism::InitialOutcome> index;
    ygg::uint_t choice {};
    ygg::float_t probability {};
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> fterm_values;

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
