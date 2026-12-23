// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_EXPRESSION_ARITY_HPP_
#define TYR_FORMALISM_EXPRESSION_ARITY_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/expression_fold.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <numeric>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

/// The parameters and function arities of the shared records (atoms, literals, function terms, function expressions and
/// operators).
namespace tyr::formalism
{

/**
 * collect_parameters
 */

void collect_parameters(ygg::float_t element, urd::Store<urd::set<ParameterPosition>>& result);

void collect_parameters(Duration element, urd::Store<urd::set<ParameterPosition>>& result);

void collect_parameters(TermView element, urd::Store<urd::set<ParameterPosition>>& result);

template<FactKind F>
void collect_parameters(AtomView<LiftedTag, F> element, urd::Store<urd::set<ParameterPosition>>& result);

template<FactKind F>
void collect_parameters(LiteralView<LiftedTag, F> element, urd::Store<urd::set<ParameterPosition>>& result);

template<FactKind F>
void collect_parameters(FunctionTermView<LiftedTag, F> element, urd::Store<urd::set<ParameterPosition>>& result);

void collect_parameters(FunctionExpressionView<LiftedTag> element, urd::Store<urd::set<ParameterPosition>>& result);

template<OperatorKind O>
void collect_parameters(BinaryOperatorView<LiftedTag, O> element, urd::Store<urd::set<ParameterPosition>>& result);

auto collect_parameters(BooleanOperatorView<LiftedTag> element);

auto collect_parameters(ConjunctiveConditionView<LiftedTag> element);

auto collect_head_parameters(RuleView<LiftedTag> element);

/**
 * Implementations
 */

inline void collect_parameters(ygg::float_t, urd::Store<urd::set<ParameterPosition>>&) {}

inline void collect_parameters(Duration, urd::Store<urd::set<ParameterPosition>>&) {}

inline void collect_parameters(TermView element, urd::Store<urd::set<ParameterPosition>>& result)
{
    visit(
        [&]<typename Alternative>(const Alternative& arg)
        {
            if constexpr (std::is_same_v<Alternative, ParameterPosition>)
                result.insert(arg);
            else if constexpr (std::is_same_v<Alternative, ObjectView>) {}
            else
                static_assert(false, "Missing case");
        },
        element);
}

template<FactKind F>
inline void collect_parameters(AtomView<LiftedTag, F> element, urd::Store<urd::set<ParameterPosition>>& result)
{
    for (const auto term : element.terms())
        collect_parameters(term, result);
}

template<FactKind F>
inline void collect_parameters(LiteralView<LiftedTag, F> element, urd::Store<urd::set<ParameterPosition>>& result)
{ collect_parameters(element.atom(), result); }

template<FactKind F>
inline void collect_parameters(FunctionTermView<LiftedTag, F> element, urd::Store<urd::set<ParameterPosition>>& result)
{
    for (const auto term : element.terms())
        collect_parameters(term, result);
}

inline void collect_parameters(FunctionExpressionView<LiftedTag> element, urd::Store<urd::set<ParameterPosition>>& result)
{
    for_each_leaf<LiftedTag>(element, [&](const auto& leaf) { collect_parameters(leaf, result); });
}

template<OperatorKind O>
inline void collect_parameters(BinaryOperatorView<LiftedTag, O> element, urd::Store<urd::set<ParameterPosition>>& result)
{
    collect_parameters(element.left_operand(), result);
    collect_parameters(element.right_operand(), result);
}

template<FactKind F>
inline auto collect_parameters(AtomView<LiftedTag, F> element)
{
    auto result = urd::Store<urd::set<ParameterPosition>> {};
    collect_parameters(element, result);
    return result;
}

template<FactKind F>
inline auto collect_parameters(LiteralView<LiftedTag, F> element)
{
    auto result = urd::Store<urd::set<ParameterPosition>> {};
    collect_parameters(element, result);
    return result;
}

template<FactKind F>
inline auto collect_parameters(FunctionTermView<LiftedTag, F> element)
{
    auto result = urd::Store<urd::set<ParameterPosition>> {};
    collect_parameters(element, result);
    return result;
}

inline auto collect_parameters(BooleanOperatorView<LiftedTag> element)
{
    auto result = urd::Store<urd::set<ParameterPosition>> {};
    collect_parameters(element, result);
    return result;
}

inline auto collect_parameters(ConjunctiveConditionView<LiftedTag> element)
{
    auto result = urd::Store<urd::set<ParameterPosition>> {};
    for_each_literal(element, [&](const auto literal) { collect_parameters(literal, result); });
    for (const auto constraint : element.numeric_constraints())
        collect_parameters(constraint, result);
    return result;
}

inline auto collect_head_parameters(RuleView<LiftedTag> element)
{
    auto result = urd::Store<urd::set<ParameterPosition>> {};
    for_each_head(element, [&](const auto head) { collect_parameters(head, result); });
    return result;
}

/**
 * max_fterm_arity
 */

inline size_t max_fterm_arity(ygg::float_t element);

inline size_t max_fterm_arity(Duration element);

template<FactKind F>
size_t max_fterm_arity(FunctionTermView<LiftedTag, F> element);

size_t max_fterm_arity(FunctionExpressionView<LiftedTag> element);

template<OperatorKind O>
size_t max_fterm_arity(BinaryOperatorView<LiftedTag, O> element);

/**
 * Implementations
 */

inline size_t max_fterm_arity(ygg::float_t) { return 0; }

inline size_t max_fterm_arity(Duration) { return 0; }

template<FactKind F>
inline size_t max_fterm_arity(FunctionTermView<LiftedTag, F> element)
{ return element.function().arity(); }

inline size_t max_fterm_arity(FunctionExpressionView<LiftedTag> element)
{
    auto arity = size_t { 0 };
    for_each_leaf<LiftedTag>(element, [&](const auto& leaf) { arity = std::max(arity, max_fterm_arity(leaf)); });
    return arity;
}

template<OperatorKind O>
inline size_t max_fterm_arity(BinaryOperatorView<LiftedTag, O> element)
{ return std::max(max_fterm_arity(element.left_operand()), max_fterm_arity(element.right_operand())); }

/**
 * parameter_arity
 */

template<FactKind F>
inline size_t parameter_arity(LiteralView<LiftedTag, F> element)
{ return collect_parameters(element).size(); }

template<FactKind F>
inline size_t parameter_arity(FunctionTermView<LiftedTag, F> element)
{ return collect_parameters(element).size(); }

inline size_t parameter_arity(BooleanOperatorView<LiftedTag> element) { return collect_parameters(element).size(); }

}

#endif
