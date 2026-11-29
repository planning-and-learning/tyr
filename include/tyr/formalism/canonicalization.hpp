// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_CANONICALIZATION_HPP_
#define TYR_FORMALISM_CANONICALIZATION_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_data.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"

#include <concepts>
#include <urd/elements/data.hpp>
#include <utility>

namespace tyr::formalism
{

/// The canonical form of a record that is more than its fields promise (found by ADL from prepare_for_insert; a list a
/// record holds as a set says so on its field, urd::sorted and urd::unique, and yggdrasil sorts it): a commutative
/// binary operator's operands in order.
template<TaskKind T, OperatorKind O>
void canonicalize(urd::data<BinaryOperator<T, O>>& data)
{
    if constexpr (std::same_as<O, ArithmeticOperatorKind>)
    {
        if ((data.operation == ArithmeticOperatorKind::Add || data.operation == ArithmeticOperatorKind::Mul) && data.left_operand > data.right_operand)
            std::swap(data.left_operand, data.right_operand);
    }
}

}

#endif
