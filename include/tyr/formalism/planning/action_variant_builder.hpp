// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_VARIANT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_VARIANT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_builder.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of ActionVariant: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, C>
{
    urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>> index;
    urd::built_t<::tyr::formalism::ActionIndexVariant<::tyr::LiftedTag>, C> variant;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variant", &builder::variant>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&builder::variant> {};
    }
};

/// The builder of ActionVariant: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::ActionVariant<::tyr::GroundTag>, C>
{
    urd::key<::tyr::formalism::ActionVariant<::tyr::GroundTag>> index;
    urd::built_t<::tyr::formalism::ActionIndexVariant<::tyr::GroundTag>, C> variant;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variant", &builder::variant>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&builder::variant> {};
    }
};
}  // namespace urd

#endif
