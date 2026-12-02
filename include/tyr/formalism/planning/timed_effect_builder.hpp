// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TIMED_EFFECT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_TIMED_EFFECT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/conditional_effect_builder.hpp"
#include "tyr/formalism/planning/timed_effect_data.hpp"
#include "tyr/formalism/planning/timed_effect_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of TimedEffect: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, typename C>
struct builder<::tyr::formalism::TimedEffect<T>, C>
{
    urd::built_t<urd::index<::tyr::formalism::ConjunctiveCondition<T>>, C> start_condition;
    urd::built_t<urd::index<::tyr::formalism::ConjunctiveCondition<T>>, C> over_all_condition;
    urd::built_t<urd::index<::tyr::formalism::ConditionalEffect<T>>, C> effect;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"start_condition", &builder::start_condition>,
                           urd::field<"over_all_condition", &builder::over_all_condition>,
                           urd::field<"effect", &builder::effect>> {};
    }
};

}  // namespace urd

#endif
