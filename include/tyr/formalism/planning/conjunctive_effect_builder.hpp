// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_CONJUNCTIVE_EFFECT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_CONJUNCTIVE_EFFECT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_builder.hpp"
#include "tyr/formalism/numeric_effect_builder.hpp"
#include "tyr/formalism/planning/conjunctive_effect_data.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/fdr_fact_builder.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of ConjunctiveEffect: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::ConjunctiveEffect<::tyr::LiftedTag>, C>
{
    urd::key<::tyr::formalism::ConjunctiveEffect<::tyr::LiftedTag>> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::FluentTag>, C>>> literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::NumericEffect<::tyr::LiftedTag, ::tyr::formalism::FluentTag>, C>>> numeric_effects;
    std::optional<urd::child<::tyr::formalism::NumericEffect<::tyr::LiftedTag, ::tyr::formalism::TotalCostTag>, C>>
        total_cost_effect;  // :action-cost

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"literals", &builder::literals>,
                           urd::field<"numeric_effects", &builder::numeric_effects>,
                           urd::field<"total_cost_effect", &builder::total_cost_effect>> {};
    }
};

/// The builder of ConjunctiveEffect: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::ConjunctiveEffect<::tyr::GroundTag>, C>
{
    urd::key<::tyr::formalism::ConjunctiveEffect<::tyr::GroundTag>> index;
    urd::Store<urd::sequence<urd::builder<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>, C>>> add_facts;
    urd::Store<urd::sequence<urd::builder<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>, C>>> del_facts;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::NumericEffect<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> numeric_effects;
    std::optional<urd::child<::tyr::formalism::NumericEffect<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>, C>>
        total_cost_effect;  // :action-cost

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"add_facts", &builder::add_facts>,
                           urd::field<"del_facts", &builder::del_facts>,
                           urd::field<"numeric_effects", &builder::numeric_effects>,
                           urd::field<"total_cost_effect", &builder::total_cost_effect>> {};
    }
};

}  // namespace urd

#endif
