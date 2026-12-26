// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_FORMALISM_APPEND_CONDITION_HPP_
#define TYR_SRC_FORMALISM_APPEND_CONDITION_HPP_

#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/view.hpp>
#include <urd/store.hpp>

namespace tyr::formalism
{
using ConditionBuilder = urd::builder<ConjunctiveCondition<LiftedTag>, Repository>;

template<FactKind F>
void append_literal(ConditionBuilder& condition, const urd::data<Literal<LiftedTag, F>>& literal, Builder& builder)
{ urd::append(urd::builder_of(condition.*condition_literals_of<ConditionBuilder, F, LiftedTag>, builder).elements, literal); }

/// Appends the selected literals of the source.
template<typename Select>
void append_literals(ConditionBuilder& condition, ConjunctiveConditionView<LiftedTag> source, const Select& select, Builder& builder)
{
    for_each_literal(source,
                     [&](const auto literal)
                     {
                         if (select(literal))
                             append_literal(condition, urd::record(literal), builder);
                     });
}

inline void append_numeric_constraints(ConditionBuilder& condition, ConjunctiveConditionView<LiftedTag> source, Builder& builder)
{ urd::extend(urd::builder_of(condition.numeric_constraints, builder).elements, source.numeric_constraints()); }

/// Appends the literals and numeric constraints of the source.
inline void append_condition(ConditionBuilder& condition, ConjunctiveConditionView<LiftedTag> source, Builder& builder)
{
    append_literals(condition, source, [](const auto& /*literal*/) { return true; }, builder);
    append_numeric_constraints(condition, source, builder);
}
}

#endif
