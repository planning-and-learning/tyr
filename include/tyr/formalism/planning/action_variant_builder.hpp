// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_VARIANT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_VARIANT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_builder.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"

#include <boost/mp11/list.hpp>
#include <urd/elements/child.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of ActionVariant: the action it is, a child.
template<typename C>
struct builder<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, C>
{
    urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>> index;
    urd::child_variant<boost::mp11::mp_append<::tyr::formalism::ActionTypes<::tyr::LiftedTag>, ::tyr::formalism::DurativeActionTypes<::tyr::LiftedTag>>, C>
        variant;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"variant", &builder::variant>> {}; }
};

/// The builder of ActionVariant: the action it is, a child.
template<typename C>
struct builder<::tyr::formalism::ActionVariant<::tyr::GroundTag>, C>
{
    urd::key<::tyr::formalism::ActionVariant<::tyr::GroundTag>> index;
    urd::child_variant<boost::mp11::mp_append<::tyr::formalism::ActionTypes<::tyr::GroundTag>, ::tyr::formalism::DurativeActionTypes<::tyr::GroundTag>>, C>
        variant;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"variant", &builder::variant>> {}; }
};
}  // namespace urd

#endif
