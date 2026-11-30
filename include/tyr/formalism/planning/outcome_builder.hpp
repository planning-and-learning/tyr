// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_OUTCOME_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_OUTCOME_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/conditional_effect_builder.hpp"
#include "tyr/formalism/planning/outcome_data.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of Outcome: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, ::tyr::NatureEnvironment E, typename C>
struct builder<::tyr::formalism::Outcome<T, E>, C>
{
    urd::key<::tyr::formalism::Outcome<T, E>> index;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::ConditionalEffect<T>>>, C> effects;
    urd::built_t<urd::flat_vector<::tyr::formalism::Choice<T, E>>, C> choices;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"effects", &builder::effects>,
                           urd::field<"choices", &builder::choices>> {};
    }
};
}  // namespace urd

#endif
