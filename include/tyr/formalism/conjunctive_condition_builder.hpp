// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_CONJUNCTIVE_CONDITION_BUILDER_HPP_
#define TYR_FORMALISM_CONJUNCTIVE_CONDITION_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_builder.hpp"
#include "tyr/formalism/conjunctive_condition_data.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/literal_builder.hpp"
#include "tyr/formalism/planning/fdr_fact_builder.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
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

/// The builder of ConjunctiveCondition: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>, C>
{
    urd::key<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Variable, C>>> variables;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::StaticTag>, C>>> static_literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::FluentTag>, C>>> fluent_literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::DerivedTag>, C>>> derived_literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::BinaryOperator<::tyr::LiftedTag, ::tyr::formalism::BooleanOperatorKind>, C>>>
        numeric_constraints;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variables", &builder::variables>,
                           urd::field<"static_literals", &builder::static_literals>,
                           urd::field<"fluent_literals", &builder::fluent_literals>,
                           urd::field<"derived_literals", &builder::derived_literals>,
                           urd::field<"numeric_constraints", &builder::numeric_constraints>> {};
    }
};

/// The builder of ConjunctiveCondition: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>, C>
{
    urd::key<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>>> static_literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::DerivedTag>, C>>> derived_literals;
    urd::Store<urd::sequence<urd::builder<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>, C>>> positive_facts;
    urd::Store<urd::sequence<urd::builder<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>, C>>> negative_facts;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::BinaryOperator<::tyr::GroundTag, ::tyr::formalism::BooleanOperatorKind>, C>>>
        numeric_constraints;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"static_literals", &builder::static_literals>,
                           urd::field<"derived_literals", &builder::derived_literals>,
                           urd::field<"positive_facts", &builder::positive_facts>,
                           urd::field<"negative_facts", &builder::negative_facts>,
                           urd::field<"numeric_constraints", &builder::numeric_constraints>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&builder::positive_facts,
                            &builder::negative_facts,
                            &builder::static_literals,
                            &builder::derived_literals,
                            &builder::numeric_constraints> {};
    }
};

}  // namespace urd

#endif
