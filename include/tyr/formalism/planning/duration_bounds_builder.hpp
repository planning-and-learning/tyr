// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DURATION_BOUNDS_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_DURATION_BOUNDS_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/duration_bounds_data.hpp"
#include "tyr/formalism/planning/duration_bounds_view.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of DurationBounds: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, typename C>
struct builder<::tyr::formalism::DurationBounds<T>, C>
{
    urd::Store<urd::sequence<std::variant<ygg::float_t,
                                          urd::child<::tyr::formalism::UnaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::BinaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::MultiOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::FluentTag>, C>,
                                          ::tyr::formalism::Duration>>>
        min;
    urd::Store<urd::sequence<std::variant<ygg::float_t,
                                          urd::child<::tyr::formalism::UnaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::BinaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::MultiOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::FluentTag>, C>,
                                          ::tyr::formalism::Duration>>>
        strict_min;
    urd::Store<urd::sequence<std::variant<ygg::float_t,
                                          urd::child<::tyr::formalism::UnaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::BinaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::MultiOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::FluentTag>, C>,
                                          ::tyr::formalism::Duration>>>
        max;
    urd::Store<urd::sequence<std::variant<ygg::float_t,
                                          urd::child<::tyr::formalism::UnaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::BinaryOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::MultiOperator<T, ::tyr::formalism::ArithmeticOperatorKind>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>,
                                          urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::FluentTag>, C>,
                                          ::tyr::formalism::Duration>>>
        strict_max;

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
