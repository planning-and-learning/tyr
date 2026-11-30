// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_BUILDER_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/transition_data.hpp"

#include <cstdint>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of a transition's label: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::planning::Transition, C>
{
    urd::key<::tyr::planning::Transition> index;
    urd::built_t<::tyr::planning::TransitionKind, C> kind;
    urd::built_t<urd::flat_optional<urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>>, C> binding;
    urd::built_t<std::uint32_t, C> open;
    urd::built_t<urd::flat_vector<std::uint8_t>, C> branch;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"kind", &builder::kind>,
                           urd::field<"binding", &builder::binding>,
                           urd::field<"open", &builder::open>,
                           urd::field<"branch", &builder::branch>> {};
    }
};

}

#endif
