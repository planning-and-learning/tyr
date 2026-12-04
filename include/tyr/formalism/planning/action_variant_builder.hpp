// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_VARIANT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_VARIANT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_builder.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of ActionVariant: its record's members, each its counterpart (urd::counterpart): the action it is, a child.
template<typename C>
struct builder<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, C>
{
    urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>> index;
    std::variant<urd::child<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>, C>, urd::child<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::NondeterministicTag>, C>, urd::child<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::ProbabilisticTag>, C>, urd::child<::tyr::formalism::Action<::tyr::LiftedTag, ::tyr::GeneralTag>, C>, urd::child<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::DeterministicTag>, C>, urd::child<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::NondeterministicTag>, C>, urd::child<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::ProbabilisticTag>, C>, urd::child<::tyr::formalism::DurativeAction<::tyr::LiftedTag, ::tyr::GeneralTag>, C>> variant;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variant", &builder::variant>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&builder::variant> {};
    }
};

/// The builder of ActionVariant: its record's members, each its counterpart (urd::counterpart): the action it is, a child.
template<typename C>
struct builder<::tyr::formalism::ActionVariant<::tyr::GroundTag>, C>
{
    urd::key<::tyr::formalism::ActionVariant<::tyr::GroundTag>> index;
    std::variant<urd::child<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>, C>, urd::child<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::NondeterministicTag>, C>, urd::child<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::ProbabilisticTag>, C>, urd::child<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::GeneralTag>, C>, urd::child<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::DeterministicTag>, C>, urd::child<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::NondeterministicTag>, C>, urd::child<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::ProbabilisticTag>, C>, urd::child<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::GeneralTag>, C>> variant;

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
