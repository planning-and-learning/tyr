// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_CONDITIONAL_EFFECT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_CONDITIONAL_EFFECT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/conditional_effect_data.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_builder.hpp"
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

/// The builder of ConditionalEffect: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>, C>
{
    urd::key<::tyr::formalism::ConditionalEffect<::tyr::LiftedTag>> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Variable, C>>> variables;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>, C> condition;
    urd::child<::tyr::formalism::ConjunctiveEffect<::tyr::LiftedTag>, C> effect;

    static constexpr auto fields() noexcept
    {
        return urd::
            Fields<urd::field<"variables", &builder::variables>, urd::field<"condition", &builder::condition>, urd::field<"effect", &builder::effect>> {};
    }
};

/// The builder of ConditionalEffect: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>, C>
{
    urd::key<::tyr::formalism::ConditionalEffect<::tyr::GroundTag>> index;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>, C> condition;
    urd::child<::tyr::formalism::ConjunctiveEffect<::tyr::GroundTag>, C> effect;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"condition", &builder::condition>, urd::field<"effect", &builder::effect>> {}; }
};

}  // namespace urd

#endif
