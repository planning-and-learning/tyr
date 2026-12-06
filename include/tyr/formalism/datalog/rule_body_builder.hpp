// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_RULE_BODY_BUILDER_HPP_
#define TYR_FORMALISM_DATALOG_RULE_BODY_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_builder.hpp"
#include "tyr/formalism/datalog/rule_body_data.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/literal_builder.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of RuleBody: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::RuleBody<::tyr::GroundTag>, C>
{
    urd::key<::tyr::formalism::RuleBody<::tyr::GroundTag>> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>>> static_literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> fluent_literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::DerivedTag>, C>>> derived_literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::BinaryOperator<::tyr::GroundTag, ::tyr::formalism::BooleanOperatorKind>, C>>>
        numeric_constraints;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"static_literals", &builder::static_literals>,
                           urd::field<"fluent_literals", &builder::fluent_literals>,
                           urd::field<"derived_literals", &builder::derived_literals>,
                           urd::field<"numeric_constraints", &builder::numeric_constraints>> {};
    }
};

}  // namespace urd

#endif
