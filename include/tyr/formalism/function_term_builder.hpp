// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_FUNCTION_TERM_BUILDER_HPP_
#define TYR_FORMALISM_FUNCTION_TERM_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/function_builder.hpp"
#include "tyr/formalism/function_term_data.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/parameters_builder.hpp"

#include <concepts>
#include <type_traits>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of FunctionTerm: its record's members, each in its built form (urd::built_t).
template<::tyr::formalism::FactKind F, typename C>
struct builder<::tyr::formalism::FunctionTerm<::tyr::LiftedTag, F>, C>
{
    urd::key<::tyr::formalism::FunctionTerm<::tyr::LiftedTag, F>> index;
    urd::built_t<urd::index<::tyr::formalism::Parameters>, C> parameters;
    urd::built_t<urd::index<::tyr::formalism::Function<F>>, C> function;
    urd::built_t<::tyr::formalism::TermList, C> terms;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"parameters", &builder::parameters>, urd::field<"function", &builder::function>, urd::field<"terms", &builder::terms>> {}; }
};

/// The builder of FunctionTerm: its record's members, each in its built form (urd::built_t).
template<::tyr::formalism::FactKind F, typename C>
struct builder<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>, C>
{
    urd::key<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>> index;
    urd::built_t<urd::key<::tyr::formalism::Function<F>, ygg::Row<::tyr::formalism::Function<F>>>, C> row;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"row", &builder::row>> {}; }
};

}  // namespace urd

namespace tyr::formalism
{

/// A function expression as a builder holds it (FunctionExpression built): a number, ?duration, or an operator or a
/// function term as a child (built, or interned).
template<TaskKind T, typename C>
using BuiltFunctionExpression = std::conditional_t<std::same_as<T, GroundTag>,
                                                   std::variant<ygg::float_t,
                                                                urd::child<UnaryOperator<T, ArithmeticOperatorKind>, C>,
                                                                urd::child<BinaryOperator<T, ArithmeticOperatorKind>, C>,
                                                                urd::child<MultiOperator<T, ArithmeticOperatorKind>, C>,
                                                                urd::child<FunctionTerm<T, StaticTag>, C>,
                                                                urd::child<FunctionTerm<T, FluentTag>, C>,
                                                                urd::child<FunctionTerm<T, TotalCostTag>, C>,
                                                                urd::child<FunctionTerm<T, TotalTimeTag>, C>,
                                                                Duration>,
                                                   std::variant<ygg::float_t,
                                                                urd::child<UnaryOperator<T, ArithmeticOperatorKind>, C>,
                                                                urd::child<BinaryOperator<T, ArithmeticOperatorKind>, C>,
                                                                urd::child<MultiOperator<T, ArithmeticOperatorKind>, C>,
                                                                urd::child<FunctionTerm<T, StaticTag>, C>,
                                                                urd::child<FunctionTerm<T, FluentTag>, C>,
                                                                Duration>>;

}  // namespace tyr::formalism

#endif
