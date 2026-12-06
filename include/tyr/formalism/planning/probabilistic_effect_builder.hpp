// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_PROBABILISTIC_EFFECT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_PROBABILISTIC_EFFECT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/probabilistic_effect_data.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/formalism/planning/outcome_builder.hpp"
#include "tyr/formalism/variable_builder.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of ProbabilisticEffect: its record's members, each the counterpart of its record's.
template<::tyr::ChanceEnvironment E, typename C>
struct builder<::tyr::formalism::ProbabilisticEffect<::tyr::LiftedTag, E>, C>
{
    urd::key<::tyr::formalism::ProbabilisticEffect<::tyr::LiftedTag, E>> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Variable, C>>> variables;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>, C> condition;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Outcome<::tyr::LiftedTag, E>, C>>> outcomes;
    urd::Store<urd::sequence<ygg::float_t>> probabilities;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variables", &builder::variables>,
                           urd::field<"condition", &builder::condition>,
                           urd::field<"outcomes", &builder::outcomes>,
                           urd::field<"probabilities", &builder::probabilities>> {};
    }
};

/// The builder of ProbabilisticEffect: its record's members, each the counterpart of its record's.
template<::tyr::ChanceEnvironment E, typename C>
struct builder<::tyr::formalism::ProbabilisticEffect<::tyr::GroundTag, E>, C>
{
    urd::key<::tyr::formalism::ProbabilisticEffect<::tyr::GroundTag, E>> index;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>, C> condition;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Outcome<::tyr::GroundTag, E>, C>>> outcomes;
    urd::Store<urd::sequence<ygg::float_t>> probabilities;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"condition", &builder::condition>,
                           urd::field<"outcomes", &builder::outcomes>,
                           urd::field<"probabilities", &builder::probabilities>> {};
    }
};
}  // namespace urd

#endif
