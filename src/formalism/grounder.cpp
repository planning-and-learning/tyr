// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/grounder.hpp"

#ifndef TYR_HEADER_INSTANTIATION

namespace tyr::formalism
{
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
