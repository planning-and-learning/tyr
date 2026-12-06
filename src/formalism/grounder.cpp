// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/grounder.hpp"

#include "tyr/formalism/grounder_impl.hpp"
#include "tyr/formalism/repository.hpp"

#include <concepts>
#include <type_traits>
#include <variant>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism
{
void ground(TermListView terms, const GroundingContext<Builder, Repository>& context, urd::Store<urd::sequence<ygg::Value>>& values)
{
    values.clear();
    for (const auto term : terms)
        visit(
            [&]<typename Alternative>(Alternative arg)
            {
                if constexpr (std::same_as<Alternative, ParameterPosition>)
                    values.push_back(context.binding()[arg.value].value);
                else if constexpr (std::same_as<Alternative, ObjectView>)
                    values.push_back(arg.index().value);
                else
                    static_assert(false, "Missing case");
            },
            term);
}

FunctionExpressionView<GroundTag> ground(FunctionExpressionView<LiftedTag> element, GroundingContext<Builder, Repository>& context)
{
    return std::visit(
        [&]<typename Alternative>(const Alternative& arg) -> FunctionExpressionView<GroundTag>
        {
            if constexpr (std::is_same_v<Alternative, ygg::float_t> || std::is_same_v<Alternative, Duration>)
                return arg;
            else
                return ground(arg, context).first;
        },
        element);
}

std::pair<UnaryOperatorView<GroundTag, ArithmeticOperatorKind>, bool> ground(UnaryOperatorView<LiftedTag, ArithmeticOperatorKind> element,
                                                                                    GroundingContext<Builder, Repository>& context)
{
    auto unary = checkout<UnaryOperator<GroundTag, ArithmeticOperatorKind>>(context.builder());

    unary->operation = element.operation();
    urd::assign(unary->operand, ground(element.operand(), context));

    return context.destination().insert(*unary, context.builder());
}

std::pair<MultiOperatorView<GroundTag, ArithmeticOperatorKind>, bool> ground(MultiOperatorView<LiftedTag, ArithmeticOperatorKind> element,
                                                                                    GroundingContext<Builder, Repository>& context)
{
    auto multi = checkout<MultiOperator<GroundTag, ArithmeticOperatorKind>>(context.builder());

    multi->operation = element.operation();
    for (const auto arg : element.operands())
        urd::append(multi->operands, ground(arg, context));

    return context.destination().insert(*multi, context.builder());
}
}

#ifndef TYR_HEADER_INSTANTIATION

namespace tyr::formalism
{
template std::pair<PredicateRowKey<StaticTag>, bool> ground_row(AtomView<LiftedTag, StaticTag> element, GroundingContext<Builder, Repository>& context);
template std::pair<PredicateRowKey<FluentTag>, bool> ground_row(AtomView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context);
template std::pair<PredicateRowKey<DerivedTag>, bool> ground_row(AtomView<LiftedTag, DerivedTag> element, GroundingContext<Builder, Repository>& context);
template std::pair<PredicateRowView<StaticTag>, bool> ground_binding(AtomView<LiftedTag, StaticTag> element, GroundingContext<Builder, Repository>& context);
template std::pair<PredicateRowView<FluentTag>, bool> ground_binding(AtomView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context);
template std::pair<PredicateRowView<DerivedTag>, bool> ground_binding(AtomView<LiftedTag, DerivedTag> element, GroundingContext<Builder, Repository>& context);
template std::pair<FunctionRowView<StaticTag>, bool> ground_binding(FunctionTermView<LiftedTag, StaticTag> element,
                                                                    GroundingContext<Builder, Repository>& context);
template std::pair<FunctionRowView<FluentTag>, bool> ground_binding(FunctionTermView<LiftedTag, FluentTag> element,
                                                                    GroundingContext<Builder, Repository>& context);
template std::pair<FunctionRowView<TotalCostTag>, bool> ground_binding(FunctionTermView<LiftedTag, TotalCostTag> element,
                                                                       GroundingContext<Builder, Repository>& context);
template std::pair<FunctionRowView<TotalTimeTag>, bool> ground_binding(FunctionTermView<LiftedTag, TotalTimeTag> element,
                                                                       GroundingContext<Builder, Repository>& context);
template std::optional<FunctionRowView<StaticTag>> try_ground_binding(FunctionTermView<LiftedTag, StaticTag> element,
                                                                      GroundingContext<Builder, Repository>& context);
template std::optional<FunctionRowView<FluentTag>> try_ground_binding(FunctionTermView<LiftedTag, FluentTag> element,
                                                                      GroundingContext<Builder, Repository>& context);
template std::optional<FunctionRowView<TotalCostTag>> try_ground_binding(FunctionTermView<LiftedTag, TotalCostTag> element,
                                                                         GroundingContext<Builder, Repository>& context);
template std::optional<FunctionRowView<TotalTimeTag>> try_ground_binding(FunctionTermView<LiftedTag, TotalTimeTag> element,
                                                                         GroundingContext<Builder, Repository>& context);
template std::optional<PredicateRowView<StaticTag>> try_ground_binding(AtomView<LiftedTag, StaticTag> element, GroundingContext<Builder, Repository>& context);
template std::optional<PredicateRowView<FluentTag>> try_ground_binding(AtomView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context);
template std::optional<PredicateRowView<DerivedTag>> try_ground_binding(AtomView<LiftedTag, DerivedTag> element,
                                                                        GroundingContext<Builder, Repository>& context);

template std::pair<FunctionTermView<GroundTag, StaticTag>, bool> ground(FunctionTermView<LiftedTag, StaticTag> element,
                                                                        GroundingContext<Builder, Repository>& context);
template std::pair<FunctionTermView<GroundTag, FluentTag>, bool> ground(FunctionTermView<LiftedTag, FluentTag> element,
                                                                        GroundingContext<Builder, Repository>& context);
template std::pair<FunctionTermView<GroundTag, TotalCostTag>, bool> ground(FunctionTermView<LiftedTag, TotalCostTag> element,
                                                                           GroundingContext<Builder, Repository>& context);
template std::pair<FunctionTermView<GroundTag, TotalTimeTag>, bool> ground(FunctionTermView<LiftedTag, TotalTimeTag> element,
                                                                           GroundingContext<Builder, Repository>& context);

template std::pair<BinaryOperatorView<GroundTag, ArithmeticOperatorKind>, bool> ground(BinaryOperatorView<LiftedTag, ArithmeticOperatorKind> element,
                                                                                       GroundingContext<Builder, Repository>& context);
template std::pair<BinaryOperatorView<GroundTag, BooleanOperatorKind>, bool> ground(BinaryOperatorView<LiftedTag, BooleanOperatorKind> element,
                                                                                    GroundingContext<Builder, Repository>& context);

template std::pair<AtomView<GroundTag, StaticTag>, bool> ground(AtomView<LiftedTag, StaticTag> element,
                                                                GroundingContext<Builder, Repository>& grounder_context);
template std::pair<AtomView<GroundTag, FluentTag>, bool> ground(AtomView<LiftedTag, FluentTag> element,
                                                                GroundingContext<Builder, Repository>& grounder_context);
template std::pair<AtomView<GroundTag, DerivedTag>, bool> ground(AtomView<LiftedTag, DerivedTag> element,
                                                                 GroundingContext<Builder, Repository>& grounder_context);

template std::pair<LiteralView<GroundTag, StaticTag>, bool> ground(LiteralView<LiftedTag, StaticTag> element, GroundingContext<Builder, Repository>& context);
template std::pair<LiteralView<GroundTag, FluentTag>, bool> ground(LiteralView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context);
template std::pair<LiteralView<GroundTag, DerivedTag>, bool> ground(LiteralView<LiftedTag, DerivedTag> element, GroundingContext<Builder, Repository>& context);

template std::pair<NumericEffectView<GroundTag, FluentTag>, bool> ground(NumericEffectView<LiftedTag, FluentTag> element,
                                                                         GroundingContext<Builder, Repository>& context);
template std::pair<NumericEffectView<GroundTag, TotalCostTag>, bool> ground(NumericEffectView<LiftedTag, TotalCostTag> element,
                                                                            GroundingContext<Builder, Repository>& context);

template std::optional<FunctionTermView<GroundTag, StaticTag>> try_ground(FunctionTermView<LiftedTag, StaticTag> element,
                                                                          GroundingContext<Builder, Repository>& context);
template std::optional<FunctionTermView<GroundTag, FluentTag>> try_ground(FunctionTermView<LiftedTag, FluentTag> element,
                                                                          GroundingContext<Builder, Repository>& context);
template std::optional<FunctionTermView<GroundTag, TotalCostTag>> try_ground(FunctionTermView<LiftedTag, TotalCostTag> element,
                                                                             GroundingContext<Builder, Repository>& context);
template std::optional<FunctionTermView<GroundTag, TotalTimeTag>> try_ground(FunctionTermView<LiftedTag, TotalTimeTag> element,
                                                                             GroundingContext<Builder, Repository>& context);

template std::optional<AtomView<GroundTag, StaticTag>> try_ground(AtomView<LiftedTag, StaticTag> element, GroundingContext<Builder, Repository>& context);
template std::optional<AtomView<GroundTag, FluentTag>> try_ground(AtomView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context);
template std::optional<AtomView<GroundTag, DerivedTag>> try_ground(AtomView<LiftedTag, DerivedTag> element, GroundingContext<Builder, Repository>& context);
}

#endif
