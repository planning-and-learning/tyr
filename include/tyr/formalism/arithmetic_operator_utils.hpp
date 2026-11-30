// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_ARITHMETIC_OPERATOR_UTILS_HPP_
#define TYR_FORMALISM_ARITHMETIC_OPERATOR_UTILS_HPP_

#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"

#include <concepts>
#include <limits>
#include <stdexcept>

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

}

#endif
