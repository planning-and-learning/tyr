// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/grounder.hpp"

#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/planning/binary_constraint_builder.hpp"
#include "tyr/formalism/planning/binary_constraint_view.hpp"
#include "tyr/formalism/planning/bounded_binary_constraint_builder.hpp"
#include "tyr/formalism/planning/bounded_binary_constraint_view.hpp"
#include "tyr/formalism/planning/bounded_constraint_builder.hpp"
#include "tyr/formalism/planning/bounded_constraint_view.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_builder.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_view.hpp"
#include "tyr/formalism/planning/interval_constraint_builder.hpp"
#include "tyr/formalism/planning/interval_constraint_view.hpp"
#include "tyr/formalism/planning/multi_constraint_builder.hpp"
#include "tyr/formalism/planning/multi_constraint_view.hpp"
#include "tyr/formalism/planning/preference_constraint_builder.hpp"
#include "tyr/formalism/planning/preference_constraint_view.hpp"
#include "tyr/formalism/planning/quantified_constraint_builder.hpp"
#include "tyr/formalism/planning/quantified_constraint_view.hpp"
#include "tyr/formalism/planning/state_constraint_builder.hpp"
#include "tyr/formalism/planning/state_constraint_view.hpp"
#include "tyr/formalism/planning/unary_constraint_builder.hpp"
#include "tyr/formalism/planning/unary_constraint_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11/algorithm.hpp>
#include <concepts>
#include <cstdint>
#include <span>
#include <urd/elements/children.hpp>
#include <variant>

namespace tyr::formalism
{

urd::data<FDRFact<FluentTag>> ground(AtomView<LiftedTag, FluentTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    const auto fact = fdr.fact(ground(element, context).first);
    return urd::make<FDRFact<FluentTag>>(fact.variable(), fact.value());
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
        conj_cond->static_literals.push_back(ground(literal, context).first);
    for (const auto literal : element.template literals<FluentTag>())
    {
        if (literal.polarity())
            conj_cond->positive_facts.push_back(ground(literal.atom(), context, fdr));
        else
            conj_cond->negative_facts.push_back(ground(literal.atom(), context, fdr));
    }
    for (const auto literal : element.template literals<DerivedTag>())
        conj_cond->derived_literals.push_back(ground(literal, context).first);
    for (const auto numeric_constraint : element.numeric_constraints())
        conj_cond->numeric_constraints.push_back(ground(numeric_constraint, context).first);

    return context.destination().insert(*conj_cond, context.builder());
}

std::pair<ConjunctiveEffectView<GroundTag>, bool>
ground(ConjunctiveEffectView<LiftedTag> element, GroundingContext<Builder, Repository>& context, FDRContext& fdr)
{
    auto conj_eff = checkout<ConjunctiveEffect<GroundTag>>(context.builder());

    for (const auto literal : element.literals())
    {
        const auto new_fact = ground(literal.atom(), context, fdr);
        if (literal.polarity())
            conj_eff->add_facts.push_back(new_fact);
        else
            conj_eff->del_facts.push_back(new_fact);
    }
    for (const auto numeric_effect : element.numeric_effects())
        conj_eff->numeric_effects.push_back(ground(numeric_effect, context).first);
    if (element.total_cost_effect().has_value())
        conj_eff->total_cost_effect = ground(element.total_cost_effect().value(), context).first;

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

namespace
{
/// The record a ground builder writes, interned, as the formula it is.
template<typename R>
Constraint<GroundTag> interned(urd::handle<urd::builder<R, Repository>>& record, GroundingContext<Builder, Repository>& context)
{ return Constraint<GroundTag>(context.destination().insert(*record, context.builder()).first.index()); }

/// Calls `instance()` once for each assignment of the objects of their domains to `variables` appended to the context's
/// binding (each variable over its own domain, in lexicographic order of their positions there; none where a domain is
/// empty), the binding restored after.
template<typename Variables, typename Instance>
void for_each_instance(GroundingContext<Builder, Repository>& context,
                       const Variables& variables,
                       const analysis::ConstraintDomainMap& domains,
                       Instance instance)
{
    auto objects = std::vector<const urd::Store<urd::sequence<urd::index<Object>>>*>();
    for (const auto variable : variables)
    {
        const auto& domain = domains.at(variable.index()).objects;
        if (domain.empty())
            return;
        objects.push_back(&domain);
    }
    const auto count = objects.size();
    auto& binding = context.binding();
    const auto base = binding.size();
    auto positions = std::vector<std::size_t>(count, 0);
    binding.resize(base + count);
    while (true)
    {
        for (std::size_t i = 0; i < count; ++i)
            binding[base + i] = (*objects[i])[positions[i]];
        instance();
        auto i = count;
        while (i > 0 && ++positions[i - 1] == objects[i - 1]->size())
            positions[--i] = 0;
        if (i == 0)
            break;
    }
    binding.resize(base);
}

using Domains = analysis::ConstraintDomainMap;
using Context = GroundingContext<Builder, Repository>;

/// A state formula: its condition ground by `ground_condition`, false (the empty disjunction) where it can never hold.
Constraint<GroundTag> ground_record(StateConstraintView<LiftedTag> record, Context& context, const Domains& /*domains*/, GroundStateCondition ground_condition)
{
    const auto condition = ground_condition(record.condition());
    if (!condition.has_value())
    {
        auto never = checkout<MultiConstraint<GroundTag, OrTag>>(context.builder());
        never->operands.clear();
        return interned(never, context);
    }
    auto ground_record = checkout<StateConstraint<GroundTag>>(context.builder());
    ground_record->condition = condition->index();
    return interned(ground_record, context);
}

template<MultiConstraintOperator O>
Constraint<GroundTag> ground_record(MultiConstraintView<LiftedTag, O> record, Context& context, const Domains& domains, GroundStateCondition ground_condition)
{
    auto ground_record = checkout<MultiConstraint<GroundTag, O>>(context.builder());
    for (const auto operand : record.operands())
        ground_record->operands.emplace_back() = ground(operand, context, domains, ground_condition);
    return interned(ground_record, context);
}

/// A universal quantifier as the conjunction of its instances, an existential one as their disjunction.
template<QuantifiedConstraintOperator O>
Constraint<GroundTag> ground_record(QuantifiedConstraintView<LiftedTag, O> record, Context& context, const Domains& domains, GroundStateCondition ground_condition)
{
    using Connective = std::conditional_t<std::same_as<O, ForallTag>, AndTag, OrTag>;
    auto ground_record = checkout<MultiConstraint<GroundTag, Connective>>(context.builder());
    for_each_instance(context, record.variables(), domains, [&] { ground_record->operands.emplace_back() = ground(record.operand(), context, domains, ground_condition); });
    return interned(ground_record, context);
}

template<UnaryConstraintOperator O>
Constraint<GroundTag> ground_record(UnaryConstraintView<LiftedTag, O> record, Context& context, const Domains& domains, GroundStateCondition ground_condition)
{
    auto ground_record = checkout<UnaryConstraint<GroundTag, O>>(context.builder());
    ground_record->operand = ground(record.operand(), context, domains, ground_condition);
    return interned(ground_record, context);
}

template<BinaryConstraintOperator O>
Constraint<GroundTag> ground_record(BinaryConstraintView<LiftedTag, O> record, Context& context, const Domains& domains, GroundStateCondition ground_condition)
{
    auto ground_record = checkout<BinaryConstraint<GroundTag, O>>(context.builder());
    ground_record->left_operand = ground(record.left_operand(), context, domains, ground_condition);
    ground_record->right_operand = ground(record.right_operand(), context, domains, ground_condition);
    return interned(ground_record, context);
}

template<BoundedConstraintOperator O>
Constraint<GroundTag> ground_record(BoundedConstraintView<LiftedTag, O> record, Context& context, const Domains& domains, GroundStateCondition ground_condition)
{
    auto ground_record = checkout<BoundedConstraint<GroundTag, O>>(context.builder());
    ground_record->bound = record.bound();
    ground_record->operand = ground(record.operand(), context, domains, ground_condition);
    return interned(ground_record, context);
}

template<BoundedBinaryConstraintOperator O>
Constraint<GroundTag> ground_record(BoundedBinaryConstraintView<LiftedTag, O> record, Context& context, const Domains& domains, GroundStateCondition ground_condition)
{
    auto ground_record = checkout<BoundedBinaryConstraint<GroundTag, O>>(context.builder());
    ground_record->bound = record.bound();
    ground_record->left_operand = ground(record.left_operand(), context, domains, ground_condition);
    ground_record->right_operand = ground(record.right_operand(), context, domains, ground_condition);
    return interned(ground_record, context);
}

template<IntervalConstraintOperator O>
Constraint<GroundTag> ground_record(IntervalConstraintView<LiftedTag, O> record, Context& context, const Domains& domains, GroundStateCondition ground_condition)
{
    auto ground_record = checkout<IntervalConstraint<GroundTag, O>>(context.builder());
    ground_record->lower = record.lower();
    ground_record->upper = record.upper();
    ground_record->operand = ground(record.operand(), context, domains, ground_condition);
    return interned(ground_record, context);
}

template<IntervalBinaryConstraintOperator O>
Constraint<GroundTag> ground_record(IntervalBinaryConstraintView<LiftedTag, O> record, Context& context, const Domains& domains, GroundStateCondition ground_condition)
{
    auto ground_record = checkout<IntervalBinaryConstraint<GroundTag, O>>(context.builder());
    ground_record->lower = record.lower();
    ground_record->upper = record.upper();
    ground_record->left_operand = ground(record.left_operand(), context, domains, ground_condition);
    ground_record->right_operand = ground(record.right_operand(), context, domains, ground_condition);
    return interned(ground_record, context);
}

Constraint<GroundTag> ground_record(PreferenceConstraintView<LiftedTag> record, Context& context, const Domains& domains, GroundStateCondition ground_condition)
{
    auto ground_record = checkout<PreferenceConstraint<GroundTag>>(context.builder());
    ground_record->preference = record.preference();
    ground_record->operand = ground(record.operand(), context, domains, ground_condition);
    return interned(ground_record, context);
}
}  // namespace

namespace
{
/// The lifted records a substitution rebuilds: a formula's (FormulaRecordTypes) and the parameter lists of its atoms and
/// function terms.
using SubstitutedRecords = boost::mp11::mp_push_back<FormulaRecordTypes<LiftedTag>, Parameters>;

/// Positions [first, first + objects.size()) bound to `objects`, those after moved down.
struct Substitution
{
    std::uint32_t first;
    std::span<const urd::index<Object>> objects;
    Builder* builder;
    Repository* repository;

    [[nodiscard]] std::uint32_t count() const noexcept { return static_cast<std::uint32_t>(objects.size()); }
};

/// A record with the substitution applied: rebuilt over its children substituted, its terms rewritten (an atom's, a
/// function term's) and the substituted variables dropped from its scope (a condition's, a parameter list's); any other
/// record as it is.
template<typename R>
urd::index_view<R, Repository> substituted(urd::index_view<R, Repository> record, const Substitution& substitution)
{
    if constexpr (!boost::mp11::mp_contains<SubstitutedRecords, R>::value)
        return record;
    else
    {
        auto built = checkout<R>(*substitution.builder);
        urd::build_from(record,
                        *built,
                        [&]<typename C>(const urd::index_view<C, Repository>& child) -> urd::index_view<C, Repository> { return substituted(child, substitution); });
        if constexpr (boost::mp11::mp_contains<AtomTypes<LiftedTag>, R>::value || boost::mp11::mp_contains<FunctionTermTypes<LiftedTag>, R>::value)
        {
            built->terms.clear();
            for (const auto term : record.terms())
                std::visit(
                    [&]<typename T>(const T& value)
                    {
                        if constexpr (!std::same_as<T, ParameterPosition>)
                            built->terms.emplace_back(value.index());
                        else if (value.value < substitution.first)
                            built->terms.emplace_back(value);
                        else if (value.value < substitution.first + substitution.count())
                            built->terms.emplace_back(substitution.objects[value.value - substitution.first]);
                        else
                            built->terms.emplace_back(ParameterPosition(value.value - substitution.count()));
                    },
                    term);
        }
        if constexpr (std::same_as<R, ConjunctiveCondition<LiftedTag>> || std::same_as<R, Parameters>)
        {
            const auto begin = built->variables.begin() + static_cast<std::ptrdiff_t>(substitution.first);
            built->variables.erase(begin, begin + static_cast<std::ptrdiff_t>(substitution.count()));
        }
        return substitution.repository->insert(*built, *substitution.builder).first;
    }
}
}

Constraint<LiftedTag>
substitute(ConstraintView<LiftedTag> element, std::uint32_t first, std::span<const urd::index<Object>> objects, Builder& builder, Repository& repository)
{
    const auto substitution = Substitution { first, objects, &builder, &repository };
    return std::visit([&](const auto& record) { return Constraint<LiftedTag>(substituted(record, substitution).index()); }, element);
}

Constraint<GroundTag> ground(ConstraintView<LiftedTag> element,
                             GroundingContext<Builder, Repository>& context,
                             const analysis::ConstraintDomainMap& domains,
                             GroundStateCondition ground_condition)
{ return std::visit([&](const auto& record) { return ground_record(record, context, domains, ground_condition); }, element); }

}
