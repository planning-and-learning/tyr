// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/effect_binder.hpp"

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/grounder.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"

namespace tyr::formalism
{

FunctionExpressionView<GroundTag> ground(FunctionExpressionView<LiftedTag> expression, Binder<LiftedTag> binder)
{ return ground(expression, *binder.grounder); }

void for_each_fact(FDRFactListView<FluentTag> facts, bool positive, ForEachFact callback)
{
    for (const auto fact : facts)
        callback(urd::data<FDRFact<FluentTag>>(fact.variable().index(), fact.value()), positive);
}

void for_each_fact(LiteralListView<LiftedTag, FluentTag> literals, Binder<LiftedTag> binder, ForEachFact callback)
{
    for (const auto literal : literals)
    {
        const auto fact = binder.fdr->fact(ground(literal.atom(), *binder.grounder).first);
        callback(urd::data<FDRFact<FluentTag>>(fact.variable().index(), fact.value()), literal.polarity());
    }
}

void for_each_fact(ConjunctiveConditionView<GroundTag> condition, Binder<GroundTag> /*binder*/, ForEachFact callback)
{
    for_each_fact(condition.template facts<PositiveTag>(), true, callback);
    for_each_fact(condition.template facts<NegativeTag>(), false, callback);
}

void for_each_fact(ConjunctiveConditionView<LiftedTag> condition, Binder<LiftedTag> binder, ForEachFact callback)
{ for_each_fact(condition.template literals<FluentTag>(), binder, callback); }

void for_each_fact(ConditionalEffectView<GroundTag> effect, Binder<GroundTag> /*binder*/, ForEachFact callback)
{
    for_each_fact(effect.effect().template facts<NegativeTag>(), false, callback);
    for_each_fact(effect.effect().template facts<PositiveTag>(), true, callback);
}

void for_each_fact(ConditionalEffectView<LiftedTag> effect, Binder<LiftedTag> binder, ForEachFact callback)
{ for_each_fact(effect.effect().literals(), binder, callback); }

}  // namespace tyr::formalism
