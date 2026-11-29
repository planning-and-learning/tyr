// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_ARITHMETIC_OPERATOR_UTILS_HPP_
#define TYR_FORMALISM_ARITHMETIC_OPERATOR_UTILS_HPP_

#include "tyr/formalism/enums.hpp"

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
            return lhs / rhs;
    }
    throw std::invalid_argument("invalid ArithmeticOperatorKind");
}

}

#endif
