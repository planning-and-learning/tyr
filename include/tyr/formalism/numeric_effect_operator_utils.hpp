// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_NUMERIC_EFFECT_OPERATOR_UTILS_HPP_
#define TYR_FORMALISM_NUMERIC_EFFECT_OPERATOR_UTILS_HPP_

#include "tyr/formalism/enums.hpp"

#include <stdexcept>

namespace tyr::formalism
{
/**
 * Float
 */

template<typename T>
inline T apply(NumericEffectOperatorKind op, const T& lhs, T rhs)
{
    switch (op)
    {
        case NumericEffectOperatorKind::Assign:
            return rhs;
        case NumericEffectOperatorKind::Increase:
            return lhs + rhs;
        case NumericEffectOperatorKind::Decrease:
            return lhs - rhs;
        case NumericEffectOperatorKind::ScaleUp:
            return lhs * rhs;
        case NumericEffectOperatorKind::ScaleDown:
            return lhs / rhs;
    }
    throw std::invalid_argument("invalid NumericEffectOperatorKind");
}
}

#endif
