// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_ARITHMETIC_OPERATOR_UTILS_HPP_
#define TYR_FORMALISM_ARITHMETIC_OPERATOR_UTILS_HPP_

#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"

#include <concepts>
#include <limits>
#include <stdexcept>
#include <yggdrasil/core/config.hpp>

namespace tyr::formalism
{
/**
 * Float
 */

template<typename T>
inline T apply(ArithmeticOperatorKind op, const T& el)
{
    if (op != ArithmeticOperatorKind::Sub)
        throw std::invalid_argument("arithmetic operator is not unary");
    return -el;
}

/// `lhs op rhs`. A number divided by zero is undefined (PDDL): NaN, as every undefined value; zero as tyr compares (within
/// its tolerance, FloatCmp). An interval (ygg::ClosedInterval) divides as its own operator/ says.
template<typename T>
inline T apply(ArithmeticOperatorKind op, const T& lhs, const T& rhs)
{
    switch (op)
    {
        case ArithmeticOperatorKind::Add:
            return lhs + rhs;
        case ArithmeticOperatorKind::Sub:
            return lhs - rhs;
        case ArithmeticOperatorKind::Mul:
            return lhs * rhs;
        case ArithmeticOperatorKind::Div:
            if constexpr (std::floating_point<T>)
            {
                if (FloatCmp<T>::eq(rhs, T { 0 }))
                    return std::numeric_limits<T>::quiet_NaN();
            }
            return lhs / rhs;
    }
    throw std::invalid_argument("invalid ArithmeticOperatorKind");
}

/// What every reading of an arithmetic expression computes in (a fold: formalism::fold over a function expression,
/// planning::fold over a pool of symbolic nodes): its values (Value), a number's, and an operation's on its operands'.
/// Each fold adds the hook of its leaves (a function term's, ?duration's; a duration variable's).
template<typename A>
concept ArithmeticAlgebra = requires(const A& algebra, ygg::float_t value, ArithmeticOperatorKind op, const typename A::Value& operand) {
    typename A::Value;
    { algebra.number(value) } -> std::same_as<typename A::Value>;
    { algebra.operation(op, operand, operand) } -> std::same_as<typename A::Value>;
};

/// The operations of an algebra whose values compute them with their own operators (apply): a base of such algebras.
struct OperatorAlgebra
{
    template<typename V>
    [[nodiscard]] V operation(ArithmeticOperatorKind op, const V& left, const V& right) const
    { return apply(op, left, right); }
};

}

#endif
