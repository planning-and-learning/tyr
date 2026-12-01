// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_EXPRESSION_FOLD_HPP_
#define TYR_FORMALISM_EXPRESSION_FOLD_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/unary_operator_view.hpp"

#include <concepts>
#include <iterator>
#include <variant>
#include <yggdrasil/core/config.hpp>

// The two traversals of a function expression: fold (its value, as an algebra computes it) and for_each_leaf (its
// numbers, function terms, ?duration and is-violated, in order). Every reading of an expression is one of them.

namespace tyr::formalism
{

/// The value `algebra` gives `expression`: algebra.number(value) for a number, algebra.leaf(view) for a function term,
/// ?duration or is-violated, algebra.operation(op, left, right) for an arithmetic operation of its operands' values. A
/// unary minus is 0 - x; an operation on several operands applies left to right. The right operand is folded before the
/// left (a deterministic order: lifted evaluation grounds the terms it reads).
template<TaskKind T, ArithmeticAlgebra Algebra>
typename Algebra::Value fold(FunctionExpressionView<T> expression, Algebra& algebra)
{
    using Value = typename Algebra::Value;
    return std::visit(
        [&]<typename E>(const E& part) -> Value
        {
            if constexpr (std::same_as<E, ygg::float_t>)
                return algebra.number(part);
            else if constexpr (std::same_as<E, UnaryOperatorView<T, ArithmeticOperatorKind>>)
            {
                const auto operand = fold<T>(part.operand(), algebra);
                return algebra.operation(part.operation(), algebra.number(0), operand);
            }
            else if constexpr (std::same_as<E, BinaryOperatorView<T, ArithmeticOperatorKind>>)
            {
                const auto right = fold<T>(part.right_operand(), algebra);
                const auto left = fold<T>(part.left_operand(), algebra);
                return algebra.operation(part.operation(), left, right);
            }
            else if constexpr (std::same_as<E, MultiOperatorView<T, ArithmeticOperatorKind>>)
            {
                const auto operands = part.operands();
                auto value = fold<T>(operands.front(), algebra);
                for (auto it = std::next(operands.begin()); it != operands.end(); ++it)
                    value = algebra.operation(part.operation(), value, fold<T>(*it, algebra));
                return value;
            }
            else
                return algebra.leaf(part);
        },
        expression);
}

/// Calls `visit(leaf)` with each number, function term, ?duration and is-violated of `expression`, left to right.
template<TaskKind T, typename Visit>
void for_each_leaf(FunctionExpressionView<T> expression, const Visit& visit)
{
    std::visit(
        [&]<typename E>(const E& part)
        {
            if constexpr (std::same_as<E, UnaryOperatorView<T, ArithmeticOperatorKind>>)
                for_each_leaf<T>(part.operand(), visit);
            else if constexpr (std::same_as<E, BinaryOperatorView<T, ArithmeticOperatorKind>>)
            {
                for_each_leaf<T>(part.left_operand(), visit);
                for_each_leaf<T>(part.right_operand(), visit);
            }
            else if constexpr (std::same_as<E, MultiOperatorView<T, ArithmeticOperatorKind>>)
            {
                for (const auto operand : part.operands())
                    for_each_leaf<T>(operand, visit);
            }
            else
                visit(part);
        },
        expression);
}

}

#endif
