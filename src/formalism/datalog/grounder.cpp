// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/datalog/grounder.hpp"

#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/repository.hpp"

namespace tyr::formalism
{

std::pair<RuleBodyView<GroundTag>, bool> ground(RuleBodyView<LiftedTag> element, GroundingContext<Builder, Repository>& context)
{
    auto conj_cond = checkout<RuleBody<GroundTag>>(context.builder());

    for (const auto literal : element.template literals<StaticTag>())
        urd::append(conj_cond->static_literals, ground(literal, context).first);
    for (const auto literal : element.template literals<FluentTag>())
        urd::append(conj_cond->fluent_literals, ground(literal, context).first);
    for (const auto literal : element.template literals<DerivedTag>())
        urd::append(conj_cond->derived_literals, ground(literal, context).first);
    for (const auto numeric_constraint : element.numeric_constraints())
        urd::append(conj_cond->numeric_constraints, ground(numeric_constraint, context).first);

    return context.destination().insert(*conj_cond, context.builder());
}

std::pair<RuleRowView, bool> ground_binding(RuleView<LiftedTag> element, GroundingContext<Builder, Repository>& context)
{
    auto binding = checkout<ygg::Row<Rule<LiftedTag>>>(context.builder());

    binding->relation = element;
    for (const auto object : context.binding())
        binding->values.push_back(object.value);

    return context.destination().insert(*binding, context.builder());
}

}
