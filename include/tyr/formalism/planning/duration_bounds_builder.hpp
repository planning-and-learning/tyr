// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DURATION_BOUNDS_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_DURATION_BOUNDS_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/duration_bounds_data.hpp"
#include "tyr/formalism/planning/duration_bounds_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>

namespace urd
{

/// The builder of DurationBounds: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, typename C>
struct builder<::tyr::formalism::DurationBounds<T>, C>
{
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> min;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> strict_min;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> max;
    urd::built_t<urd::flat_vector<::tyr::formalism::FunctionExpression<T>>, C> strict_max;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"min", &builder::min>,
                           urd::field<"strict_min", &builder::strict_min>,
                           urd::field<"max", &builder::max>,
                           urd::field<"strict_max", &builder::strict_max>> {};
    }
};

}  // namespace urd

#endif
