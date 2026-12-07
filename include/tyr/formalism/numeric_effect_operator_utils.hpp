// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_NUMERIC_EFFECT_OPERATOR_UTILS_HPP_
#define TYR_FORMALISM_NUMERIC_EFFECT_OPERATOR_UTILS_HPP_

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"

#include <optional>
#include <stdexcept>

namespace tyr::formalism
{
/// The arithmetic operation a numeric effect applies to the current value and its operand (increase: +, decrease: -,
/// scale-up: *, scale-down: /); none for assign, which takes the operand.
[[nodiscard]] constexpr std::optional<ArithmeticOperatorKind> arithmetic_of(NumericEffectOperatorKind op)
{
    switch (op)
    {
        case NumericEffectOperatorKind::Assign:
            return std::nullopt;
        case NumericEffectOperatorKind::Increase:
            return ArithmeticOperatorKind::Add;
        case NumericEffectOperatorKind::Decrease:
            return ArithmeticOperatorKind::Sub;
        case NumericEffectOperatorKind::ScaleUp:
            return ArithmeticOperatorKind::Mul;
        case NumericEffectOperatorKind::ScaleDown:
            return ArithmeticOperatorKind::Div;
    }
    throw std::invalid_argument("invalid NumericEffectOperatorKind");
}

/// The value a numeric effect gives: its arithmetic operation on `lhs` (the current value) and `rhs` (its operand), the
/// operand for assign.
template<typename T>
inline T apply(NumericEffectOperatorKind op, const T& lhs, const T& rhs)
{
    const auto arithmetic = arithmetic_of(op);
    return arithmetic.has_value() ? apply(*arithmetic, lhs, rhs) : rhs;
}
}

#endif
