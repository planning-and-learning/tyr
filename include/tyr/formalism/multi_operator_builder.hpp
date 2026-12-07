// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_MULTI_OPERATOR_BUILDER_HPP_
#define TYR_FORMALISM_MULTI_OPERATOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/multi_operator_data.hpp"
#include "tyr/formalism/multi_operator_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of MultiOperator: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, ::tyr::formalism::ArithmeticOperatorKindOnly O, typename C>
struct builder<::tyr::formalism::MultiOperator<T, O>, C>
{
    urd::key<::tyr::formalism::MultiOperator<T, O>> index;
    O operation;
    urd::Store<urd::sequence<std::variant<ygg::float_t,
                                          urd::child<::tyr::formalism::UnaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::BinaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::MultiOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::FluentTag>, C>,
                                          ::tyr::formalism::Duration>>>
        operands;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"operation", &builder::operation>, urd::field<"operands", &builder::operands>> {}; }
};

}  // namespace urd

#endif
