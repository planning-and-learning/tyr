// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_NUMERIC_EFFECT_BUILDER_HPP_
#define TYR_FORMALISM_NUMERIC_EFFECT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/function_term_builder.hpp"
#include "tyr/formalism/numeric_effect_data.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>

namespace urd
{

/// The builder of NumericEffect: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, ::tyr::formalism::NumericEffectFactKind F, typename C>
struct builder<::tyr::formalism::NumericEffect<T, F>, C>
{
    urd::key<::tyr::formalism::NumericEffect<T, F>> index;
    ::tyr::formalism::NumericEffectOperatorKind operation;
    urd::child<::tyr::formalism::FunctionTerm<T, F>, C> fterm;
    std::variant<ygg::float_t,
                 urd::child<::tyr::formalism::UnaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::BinaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::MultiOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>,
                 urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::FluentTag>, C>,
                 ::tyr::formalism::Duration>
        fexpr;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"operation", &builder::operation>, urd::field<"fterm", &builder::fterm>, urd::field<"fexpr", &builder::fexpr>> {}; }
};

}  // namespace urd

#endif
