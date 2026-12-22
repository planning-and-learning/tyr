// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/grounder.hpp"

#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/repository.hpp"

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <optional>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>

namespace tyr::formalism
{

urd::data<FDRFact<FluentTag>> ground(AtomView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    const auto fact = fdr.fact(ground(element, context).first);
    return urd::data<FDRFact<FluentTag>>(fact.variable().index(), fact.value());
}

urd::data<FDRFact<FluentTag>> ground(LiteralView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    auto fact = ground(element.atom(), context, fdr);
    if (!element.polarity())
        fact.value = FDRValue::none();

    return fact;
}

std::pair<ConjunctiveConditionView<GroundTag>, bool>
ground(ConjunctiveConditionView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    auto conj_cond = checkout<ConjunctiveCondition<GroundTag>>(context.builder());

    for (const auto literal : element.template literals<StaticTag>())
        urd::append(urd::builder_of(conj_cond->static_literals, context.builder()).elements, ground(literal, context));
    for (const auto literal : element.template literals<FluentTag>())
    {
        if (literal.polarity())
            urd::append(urd::builder_of(conj_cond->positive_facts, context.builder()).elements, ground(literal.atom(), context, fdr));
        else
            urd::append(urd::builder_of(conj_cond->negative_facts, context.builder()).elements, ground(literal.atom(), context, fdr));
    }
    for (const auto literal : element.template literals<DerivedTag>())
        urd::append(urd::builder_of(conj_cond->derived_literals, context.builder()).elements, ground(literal, context));
    for (const auto numeric_constraint : element.numeric_constraints())
        urd::append(urd::builder_of(conj_cond->numeric_constraints, context.builder()).elements, ground(numeric_constraint, context).first);

    return context.destination().insert(*conj_cond, context.builder());
}

bool ground_into(ConjunctiveEffectView<LiftedTag> element,
                 GroundingContext<Builder, Repository>& context,
                 FactOf fact_of,
                 urd::builder<ConjunctiveEffect<GroundTag>, Repository>& out)
{
    // Adds first: a delete of a variable the effect assigns is overridden (deletes are applied before adds), so it goes.
    auto assigned = urd::Store<urd::sequence<urd::index<FDRVariable<FluentTag>>>> {};
    for (const auto polarity : { true, false })
        for (const auto literal : element.literals())
        {
            if (literal.polarity() != polarity)
                continue;
            const auto fact = fact_of(literal.atom());
            if (!fact)
            {
                if (polarity)
                    return false;
                continue;
            }
            if (polarity)
            {
                urd::append(urd::builder_of(out.add_facts, context.builder()).elements, *fact);
                assigned.push_back(fact->variable);
            }
            else if (std::ranges::find(assigned, fact->variable) == assigned.end())
                urd::append(urd::builder_of(out.del_facts, context.builder()).elements, *fact);
        }
    for (const auto numeric_effect : element.numeric_effects())
        urd::append(urd::builder_of(out.numeric_effects, context.builder()).elements, ground(numeric_effect, context).first);
    if (element.total_cost_effect().has_value())
        urd::assign(out.total_cost_effect, ground(element.total_cost_effect().value(), context).first);
    return true;
}

std::pair<ConjunctiveEffectView<GroundTag>, bool>
ground(ConjunctiveEffectView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    auto conj_eff = checkout<ConjunctiveEffect<GroundTag>>(context.builder());
    ground_into(element, context, [&](auto atom) { return std::optional(ground(atom, context, fdr)); }, *conj_eff);
    return context.destination().insert(*conj_eff, context.builder());
}

std::pair<ConditionalEffectView<GroundTag>, bool>
ground(ConditionalEffectView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    auto cond_effect = checkout<ConditionalEffect<GroundTag>>(context.builder());

    cond_effect->condition = ground(element.condition(), context, fdr).first;
    cond_effect->effect = ground(element.effect(), context, fdr).first;

    return context.destination().insert(*cond_effect, context.builder());
}

std::pair<ActionRowView, bool> ground(ActionVariantView<LiftedTag> action, GroundingContext<Builder, Repository>& context)
{
    auto binding = checkout<ygg::Row<ActionVariant<LiftedTag>>>(context.builder());

    binding->relation = schema_in_destination(action, context);
    for (ygg::uint_t i = 0; i < action.arity(); ++i)
        binding->values.push_back(context.binding()[i].value);

    return context.destination().insert(*binding, context.builder());
}

std::pair<AxiomRowView, bool> ground(AxiomView<LiftedTag> axiom, GroundingContext<Builder, Repository>& context)
{
    auto binding = checkout<ygg::Row<Axiom<LiftedTag>>>(context.builder());

    binding->relation = schema_in_destination(axiom, context);
    for (ygg::uint_t i = 0; i < axiom.body().arity(); ++i)
        binding->values.push_back(context.binding()[i].value);

    return context.destination().insert(*binding, context.builder());
}

std::pair<AxiomView<GroundTag>, bool>
ground(AxiomView<LiftedTag> element, GroundingContext<Builder, Repository>& context, GrounderCacheEntry<Axiom<LiftedTag>>& cache, FDRContext& fdr)
{
    const auto binding = ground(element, context).first.index();

    auto& axiom_cache = cache.container;
    if (auto it = axiom_cache.find(binding); it != axiom_cache.end())
        return { urd::resolve(it->second, context.destination()), false };

    auto axiom = checkout<Axiom<GroundTag>>(context.builder());

    axiom->row = binding;
    axiom->body = ground(element.body(), context, fdr).first;
    axiom->head = ground(element.head(), context).first;

    const auto result = context.destination().insert(*axiom, context.builder());

    axiom_cache.emplace(binding, result.first.index());

    return result;
}

}
