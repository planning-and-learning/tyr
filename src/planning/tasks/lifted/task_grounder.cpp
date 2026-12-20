// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/tasks/lifted/task_grounder.hpp"

#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/datalog/solver.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/analysis/variable_domains.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/invariants/mutexes.hpp"
#include "tyr/formalism/planning/invariants/synthesis.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/timed_literal_builder.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/programs/lifted/effect_atom_index.hpp"
#include "tyr/planning/programs/lifted/ground.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/static_state.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <algorithm>
#include <cstdint>
#include <fmt/format.h>
#include <optional>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <urd/config.hpp>
#include <urd/elements/copy.hpp>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vector>
#include <yggdrasil/formalism/copy.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{

enum class RemapStatus : std::uint8_t
{
    mapped,
    tautology,
    contradiction,
};

template<formalism::FactKind T>
RemapStatus classify_literal(formalism::AtomView<GroundTag, T> atom, bool polarity, const urd::Store<urd::set<formalism::AtomView<GroundTag, T>>>& atoms)
{
    const bool present = atoms.contains(atom);

    if (polarity)
        return present ? RemapStatus::mapped : RemapStatus::contradiction;

    return present ? RemapStatus::mapped : RemapStatus::tautology;
}

template<formalism::FactKind T>
RemapStatus classify_literal(formalism::LiteralView<GroundTag, T> literal, const urd::Store<urd::set<formalism::AtomView<GroundTag, T>>>& atoms)
{ return classify_literal(literal.atom(), literal.polarity(), atoms); }

struct RemappedFDRFact
{
    RemapStatus status = RemapStatus::contradiction;
    std::optional<formalism::FDRFactView<formalism::FluentTag>> fact;
};

RemappedFDRFact remap_fdr_fact(formalism::FDRFactView<formalism::FluentTag> fact,
                               bool polarity,
                               const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
                               const formalism::FDRContext& fdr_context,
                               formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    assert(fact.has_value());

    const auto atom = fact.atom();
    URD_ASSUME(atom.has_value());  // Asserted above: the fact has a value, hence an atom.
    const auto new_atom = context.destination().view(urd::copy(*atom, context.destination(), context.builder()));
    const auto status = classify_literal(new_atom, polarity, fluent_atoms);

    if (status != RemapStatus::mapped)
        return { status, std::nullopt };

    const auto new_fact = fdr_context.fact(new_atom);
    if (!new_fact)
        return { RemapStatus::contradiction, std::nullopt };

    return { RemapStatus::mapped, new_fact };
}

template<formalism::FactKind T>
struct RemappedLiteral
{
    RemapStatus status = RemapStatus::contradiction;
    std::optional<formalism::LiteralView<GroundTag, T>> literal;
};

/// The literal with its atom copied into the context's repository.
template<formalism::FactKind T>
formalism::LiteralView<GroundTag, T> copy_literal(formalism::LiteralView<GroundTag, T> literal,
                                                  formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    return { urd::data<formalism::Literal<GroundTag, T>>(urd::copy(literal.atom(), context.destination(), context.builder()), literal.polarity()),
             &context.destination() };
}

template<formalism::FactKind T>
RemappedLiteral<T> remap_literal(formalism::LiteralView<GroundTag, T> literal,
                                 formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                                 const urd::Store<urd::set<formalism::AtomView<GroundTag, T>>>& atoms)
{
    const auto new_literal = copy_literal(literal, context);
    const auto status = classify_literal(new_literal, atoms);

    if (status != RemapStatus::mapped)
        return { status, std::nullopt };

    return { RemapStatus::mapped, new_literal };
}

template<formalism::FactKind T>
RemappedLiteral<T> remap_literal(formalism::LiteralView<GroundTag, T> literal, const urd::Store<urd::set<formalism::AtomView<GroundTag, T>>>& atoms)
{
    const auto status = classify_literal(literal, atoms);

    if (status != RemapStatus::mapped)
        return { status, std::nullopt };

    return { RemapStatus::mapped, literal };
}

std::optional<formalism::ConjunctiveConditionView<GroundTag>>
create_ground_fdr_conjunctive_condition(formalism::ConjunctiveConditionView<GroundTag> element,
                                        const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
                                        const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>& derived_atoms,
                                        const StaticState& static_state,
                                        const formalism::FDRContext& fdr_context,
                                        formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto fdr_conj_cond = formalism::checkout<formalism::ConjunctiveCondition<GroundTag>>(context.builder());

    for (const auto literal : element.literals<formalism::StaticTag>())
    {
        const auto new_literal = copy_literal(literal, context);
        if (!is_statically_applicable(new_literal, static_state))
            return std::nullopt;
    }

    for (const auto literal : element.literals<formalism::DerivedTag>())
    {
        const auto remapped = remap_literal(literal, context, derived_atoms);

        if (remapped.status == RemapStatus::contradiction)
            return std::nullopt;

        if (remapped.status == RemapStatus::tautology)
            continue;

        URD_ASSUME(remapped.literal.has_value());  // Mapped literals are present.

        urd::append(urd::builder_of(fdr_conj_cond->derived_literals, context.builder()).elements, urd::record(*remapped.literal));
    }

    for (const auto fact : element.facts<formalism::PositiveTag>())
    {
        const auto remapped_fdr_fact = remap_fdr_fact(fact, true, fluent_atoms, fdr_context, context);

        if (remapped_fdr_fact.status == RemapStatus::contradiction)
            return std::nullopt;

        if (remapped_fdr_fact.status == RemapStatus::tautology)
            continue;

        URD_ASSUME(remapped_fdr_fact.fact.has_value());  // Mapped facts are present.

        urd::append(urd::builder_of(fdr_conj_cond->positive_facts, context.builder()).elements,
                    urd::data<formalism::FDRFact<formalism::FluentTag>>(remapped_fdr_fact.fact->variable().index(), remapped_fdr_fact.fact->value()));
    }

    for (const auto fact : element.facts<formalism::NegativeTag>())
    {
        const auto remapped_fdr_fact = remap_fdr_fact(fact, false, fluent_atoms, fdr_context, context);

        if (remapped_fdr_fact.status == RemapStatus::contradiction)
            return std::nullopt;

        if (remapped_fdr_fact.status == RemapStatus::tautology)
            continue;

        URD_ASSUME(remapped_fdr_fact.fact.has_value());  // Mapped facts are present.

        urd::append(urd::builder_of(fdr_conj_cond->negative_facts, context.builder()).elements,
                    urd::data<formalism::FDRFact<formalism::FluentTag>>(remapped_fdr_fact.fact->variable().index(), remapped_fdr_fact.fact->value()));
    }

    for (const auto numeric_constraint : element.numeric_constraints())
        urd::builder_of(fdr_conj_cond->numeric_constraints, context.builder())
            .elements.push_back(urd::copy(numeric_constraint, context.destination(), context.builder()));

    return context.destination().insert(*fdr_conj_cond, context.builder()).first;
}

std::optional<formalism::ConjunctiveConditionView<GroundTag>>
ground_pruned(formalism::ConjunctiveConditionView<LiftedTag> element,
              const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
              const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>& derived_atoms,
              const StaticState& static_state,
              formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
              const formalism::FDRContext& fdr_context)
{
    auto conj_cond = formalism::checkout<formalism::ConjunctiveCondition<GroundTag>>(context.builder());

    for (const auto literal : element.template literals<formalism::StaticTag>())
    {
        const auto new_literal = formalism::LiteralView<GroundTag, formalism::StaticTag>(ground(literal, context), &context.destination());
        if (!is_statically_applicable(new_literal, static_state))
            return std::nullopt;
    }

    for (const auto literal : element.template literals<formalism::FluentTag>())
    {
        const auto new_literal = formalism::LiteralView<GroundTag, formalism::FluentTag>(ground(literal, context), &context.destination());
        const auto remapped = remap_literal(new_literal, fluent_atoms);

        if (remapped.status == RemapStatus::contradiction)
            return std::nullopt;

        if (remapped.status == RemapStatus::tautology)
            continue;

        URD_ASSUME(remapped.literal.has_value());  // Mapped literals are present.

        const auto new_fact = fdr_context.fact(remapped.literal->atom());
        if (!new_fact)
            return std::nullopt;

        if (literal.polarity())
            urd::append(urd::builder_of(conj_cond->positive_facts, context.builder()).elements,
                        urd::data<formalism::FDRFact<formalism::FluentTag>>(new_fact->variable().index(), new_fact->value()));
        else
            urd::append(urd::builder_of(conj_cond->negative_facts, context.builder()).elements,
                        urd::data<formalism::FDRFact<formalism::FluentTag>>(new_fact->variable().index(), new_fact->value()));
    }

    for (const auto literal : element.template literals<formalism::DerivedTag>())
    {
        const auto new_literal = formalism::LiteralView<GroundTag, formalism::DerivedTag>(ground(literal, context), &context.destination());
        const auto remapped = remap_literal(new_literal, derived_atoms);

        if (remapped.status == RemapStatus::contradiction)
            return std::nullopt;

        if (remapped.status == RemapStatus::tautology)
            continue;

        URD_ASSUME(remapped.literal.has_value());  // Mapped literals are present.

        urd::append(urd::builder_of(conj_cond->derived_literals, context.builder()).elements, urd::record(*remapped.literal));
    }

    for (const auto numeric_constraint : element.numeric_constraints())
        urd::append(urd::builder_of(conj_cond->numeric_constraints, context.builder()).elements, ground(numeric_constraint, context).first);

    return context.destination().insert(*conj_cond, context.builder()).first;
}

std::optional<formalism::ConjunctiveEffectView<GroundTag>>
ground_pruned(formalism::ConjunctiveEffectView<LiftedTag> element,
              const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
              formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
              const formalism::FDRContext& fdr)
{
    auto conj_eff = formalism::checkout<formalism::ConjunctiveEffect<GroundTag>>(context.builder());

    // Adds first: a delete of a variable the effect assigns is overridden (deletes are applied before adds), so it goes.
    auto assigned = std::vector<urd::index<formalism::FDRVariable<formalism::FluentTag>>> {};
    for (const auto polarity : { true, false })
        for (const auto literal : element.literals())
        {
            if (literal.polarity() != polarity)
                continue;

            // An unreachable atom: deleting it does nothing (the literal goes); adding it cannot happen (the effect goes).
            const auto new_atom = ground(literal.atom(), context).first;
            if (!fluent_atoms.contains(new_atom))
            {
                if (polarity)
                    return std::nullopt;
                continue;
            }

            const auto new_fact = fdr.fact(new_atom);
            if (!new_fact)
                return std::nullopt;

            const auto fact = urd::data<formalism::FDRFact<formalism::FluentTag>>(new_fact->variable().index(), new_fact->value());
            if (polarity)
            {
                urd::append(urd::builder_of(conj_eff->add_facts, context.builder()).elements, fact);
                assigned.push_back(fact.variable);
            }
            else if (std::ranges::find(assigned, fact.variable) == assigned.end())
                urd::append(urd::builder_of(conj_eff->del_facts, context.builder()).elements, fact);
        }
    for (const auto numeric_effect : element.numeric_effects())
        urd::append(urd::builder_of(conj_eff->numeric_effects, context.builder()).elements, ground(numeric_effect, context).first);
    if (element.total_cost_effect().has_value())
        urd::assign(conj_eff->total_cost_effect, ground(element.total_cost_effect().value(), context).first);

    // Prune no-op effects
    if (urd::builder_of(conj_eff->add_facts, context.builder()).elements.empty() && urd::builder_of(conj_eff->del_facts, context.builder()).elements.empty()
        && urd::builder_of(conj_eff->numeric_effects, context.builder()).elements.empty() && !conj_eff->total_cost_effect)
        return std::nullopt;  // no-op

    return context.destination().insert(*conj_eff, context.builder()).first;
}

std::optional<formalism::ConditionalEffectView<GroundTag>>
ground_pruned(formalism::ConditionalEffectView<LiftedTag> element,
              const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
              const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>& derived_atoms,
              const StaticState& static_state,
              formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
              const formalism::FDRContext& fdr_context)
{
    auto cond_effect = formalism::checkout<formalism::ConditionalEffect<GroundTag>>(context.builder());

    const auto new_condition_or_nullopt = ground_pruned(element.condition(), fluent_atoms, derived_atoms, static_state, context, fdr_context);
    if (!new_condition_or_nullopt)
        return std::nullopt;

    cond_effect->condition = *new_condition_or_nullopt;

    const auto new_effect_or_nullopt = ground_pruned(element.effect(), fluent_atoms, context, fdr_context);
    if (!new_effect_or_nullopt)
        return std::nullopt;

    cond_effect->effect = *new_effect_or_nullopt;

    return context.destination().insert(*cond_effect, context.builder()).first;
}

/// Grounds the action `element` of environment E for its binding `binding` (in the context's binding) with its effects
/// grounded for each completed binding that `for_each_effect_binding` puts into the context's binding, dropping the parts
/// that no reachable atom can satisfy; none where its condition is pruned or, unless `instant` (a durative action's start
/// or end, which opens or closes the action whatever it changes), it changes nothing.
template<EnvironmentTag E, formalism::EffectBindingEnumerator ForEachEffectBinding>
std::optional<formalism::ActionView<GroundTag, E>>
ground_pruned_action(formalism::ActionView<LiftedTag, E> element,
                     formalism::ActionRowView binding,
                     bool instant,
                     const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
                     const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>& derived_atoms,
                     ForEachEffectBinding& for_each_effect_binding,
                     const StaticState& static_state,
                     formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                     const formalism::FDRContext& fdr_context)
{
    auto action = formalism::checkout<formalism::Action<GroundTag, E>>(context.builder());

    action->row = binding.index();

    const auto new_condition_or_nullopt = ground_pruned(element.condition(), fluent_atoms, derived_atoms, static_state, context, fdr_context);
    if (!new_condition_or_nullopt)
        return std::nullopt;

    action->condition = *new_condition_or_nullopt;

    for (const auto cond_effect : element.effects())
        for_each_effect_binding(cond_effect,
                                [&]
                                {
                                    const auto ground_cond_effect_or_nullopt =
                                        ground_pruned(cond_effect, fluent_atoms, derived_atoms, static_state, context, fdr_context);
                                    if (ground_cond_effect_or_nullopt.has_value())
                                        urd::append(action->effects, *ground_cond_effect_or_nullopt);
                                });
    auto changes = !action->effects.empty();
    if constexpr (NatureEnvironment<E>)
    {
        const auto ground_condition = [&](formalism::ConjunctiveConditionView<LiftedTag> condition)
        { return ground_pruned(condition, fluent_atoms, derived_atoms, static_state, context, fdr_context); };
        const auto ground_effect = [&](formalism::ConditionalEffectView<LiftedTag> effect)
        { return ground_pruned(effect, fluent_atoms, derived_atoms, static_state, context, fdr_context); };
        formalism::ground_choices<E>(element.choices(), context, for_each_effect_binding, ground_condition, ground_effect, action->choices);
        changes = changes || !action->choices.empty();
    }
    if (!changes && !instant)
        return std::nullopt;

    return context.destination().insert(*action, context.builder()).first;
}

/// The ground action of the instantaneous action `element` (ground_pruned_action, not instant): none where it is pruned.
template<EnvironmentTag E, formalism::EffectBindingEnumerator ForEachEffectBinding>
std::optional<formalism::ActionView<GroundTag, E>>
ground_pruned_snap_actions(formalism::ActionView<LiftedTag, E> element,
                           formalism::ActionRowView binding,
                           const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
                           const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>& derived_atoms,
                           ForEachEffectBinding& for_each_effect_binding,
                           const StaticState& static_state,
                           formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                           const formalism::FDRContext& fdr_context)
{ return ground_pruned_action(element, binding, false, fluent_atoms, derived_atoms, for_each_effect_binding, static_state, context, fdr_context); }

/// The ground durative action of `element`: its start and end (instant), then the rest; none where either is pruned or
/// its over-all or end condition no reachable atom satisfies (it can never end).
template<EnvironmentTag E, formalism::EffectBindingEnumerator ForEachEffectBinding>
std::optional<formalism::DurativeActionView<GroundTag, E>>
ground_pruned_snap_actions(formalism::DurativeActionView<LiftedTag, E> element,
                           formalism::ActionRowView binding,
                           const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
                           const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>& derived_atoms,
                           ForEachEffectBinding& for_each_effect_binding,
                           const StaticState& static_state,
                           formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                           const formalism::FDRContext& fdr_context)
{
    const auto start =
        ground_pruned_action(element.start(), binding, true, fluent_atoms, derived_atoms, for_each_effect_binding, static_state, context, fdr_context);
    const auto end =
        ground_pruned_action(element.end(), binding, true, fluent_atoms, derived_atoms, for_each_effect_binding, static_state, context, fdr_context);
    if (!start || !end)
        return std::nullopt;
    const auto ground_condition = [&](formalism::ConjunctiveConditionView<LiftedTag> condition)
    { return ground_pruned(condition, fluent_atoms, derived_atoms, static_state, context, fdr_context); };
    const auto ground_effect = [&](formalism::ConditionalEffectView<LiftedTag> effect)
    { return ground_pruned(effect, fluent_atoms, derived_atoms, static_state, context, fdr_context); };
    return formalism::ground_durative_action(element, *start, *end, context, for_each_effect_binding, ground_condition, ground_effect);
}

/// Grounds the action binding of the context: of `element`, the action or durative action its variant is
/// (ground_pruned_snap_actions). Its ground ActionVariant.
template<formalism::EffectBindingEnumerator ForEachEffectBinding>
std::optional<formalism::ActionVariantView<GroundTag>>
ground_pruned(formalism::ActionVariantView<LiftedTag> element,
              const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
              const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>& derived_atoms,
              ForEachEffectBinding for_each_effect_binding,
              const StaticState& static_state,
              formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
              const formalism::FDRContext& fdr_context)
{
    const auto binding = formalism::ground(element, context).first;
    auto variant = formalism::checkout<formalism::ActionVariant<GroundTag>>(context.builder());
    const auto grounded = std::visit(
        [&](auto action)
        {
            const auto grounded_action =
                ground_pruned_snap_actions(action, binding, fluent_atoms, derived_atoms, for_each_effect_binding, static_state, context, fdr_context);
            if (grounded_action)
                variant->variant = grounded_action->index();
            return grounded_action.has_value();
        },
        element.variant());
    if (!grounded)
        return std::nullopt;
    return context.destination().insert(*variant, context.builder()).first;
}

std::optional<formalism::AxiomView<GroundTag>> ground_pruned(formalism::AxiomView<LiftedTag> element,
                                                             const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& fluent_atoms,
                                                             const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>& derived_atoms,
                                                             const StaticState& static_state,
                                                             formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                                                             const formalism::FDRContext& fdr_context)
{
    auto axiom = formalism::checkout<formalism::Axiom<GroundTag>>(context.builder());

    axiom->row = ground(element, context).first;

    const auto new_body_or_nullopt = ground_pruned(element.body(), fluent_atoms, derived_atoms, static_state, context, fdr_context);
    if (!new_body_or_nullopt.has_value())
        return std::nullopt;  // body is false in all reachable states -> axiom is irrelevant

    axiom->body = *new_body_or_nullopt;

    const auto new_head = ground(element.head(), context).first;
    if (!derived_atoms.contains(new_head))
        return std::nullopt;  // head is false in all reachable states -> axiom is irrelevant

    axiom->head = new_head;

    return context.destination().insert(*axiom, context.builder()).first;
}

/// Rejects orders that are not a sequence of distinct invariants synthesized for this domain and interned into its
/// repository. Views of different repository trees can compare equal, so the repository is compared by address;
/// `synthesized` was interned below it and shares the indices of invariants interned there.
void validate_invariant_order(const formalism::InvariantViewList& invariant_order,
                              const formalism::InvariantViewList& synthesized,
                              const formalism::Repository& domain_repository)
{
    using formalism::Invariant;

    auto known = urd::Store<urd::set<urd::index<Invariant>>> {};
    for (const auto invariant : synthesized)
        known.insert(invariant.index());
    auto seen = urd::Store<urd::set<urd::index<Invariant>>> {};
    for (const auto invariant : invariant_order)
    {
        if (&invariant.context() != &domain_repository || !known.contains(invariant.index()))
            throw std::invalid_argument(fmt::format("Invariant order contains an invariant not synthesized for this domain:\n{}", invariant));
        if (!seen.insert(invariant.index()).second)
            throw std::invalid_argument(fmt::format("Invariant order contains an invariant twice:\n{}", invariant));
    }
}

/// The FDR variables' atoms. Synthesis interns into `repository`, the ground task's new layer below the domain's
/// repository: invariants already interned in the domain's repository are found there, others are added to the layer. A
/// group with an atom of `added` (one a timed initial literal or a probabilistic initial outcome makes true, whatever an
/// invariant's balance) is no invariant: its atoms are one variable each.
urd::Store<urd::sequence<formalism::AtomViewList<GroundTag, formalism::FluentTag>>>
choose_mutex_groups(const formalism::PlanningDomain& planning_domain,
                    formalism::Repository& repository,
                    const formalism::AtomViewList<GroundTag, formalism::FluentTag>& initial_atoms,
                    const formalism::AtomViewList<GroundTag, formalism::FluentTag>& fluent_atoms,
                    const std::optional<formalism::InvariantViewList>& invariant_order,
                    const urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>& added)
{
    namespace invariant = formalism::invariant;

    auto groups = urd::Store<urd::sequence<invariant::MutexGroup>> {};
    if (!invariant_order.has_value())
    {
        groups = invariant::compute_mutex_groups(initial_atoms, fluent_atoms, invariant::synthesize_invariants(planning_domain.domain(), repository));
    }
    else
    {
        if (!invariant_order->empty())
            validate_invariant_order(*invariant_order, invariant::synthesize_invariants(planning_domain.domain(), repository), *planning_domain.repository());
        groups = invariant::compute_mutex_groups_in_order(initial_atoms, fluent_atoms, *invariant_order);
    }

    auto result = urd::Store<urd::sequence<formalism::AtomViewList<GroundTag, formalism::FluentTag>>> {};
    result.reserve(groups.size());
    for (auto& group : groups)
    {
        if (std::ranges::none_of(group.atoms, [&](const auto atom) { return added.contains(atom); }))
            result.push_back(std::move(group.atoms));
        else
            for (const auto atom : group.atoms)
                result.push_back(formalism::AtomViewList<GroundTag, formalism::FluentTag> { atom });
    }
    return result;
}

/// Grounds `lifted_task` into `ground_task`, its records into `repository` through `builder`: computes the relaxed
/// reachable model and grounds the actions and axioms of its bindings. Returns the FDR context of the ground task, or none
/// if its goal is unreachable. The model lives only here: it is gone before the caller inserts the ground task.
std::shared_ptr<formalism::FDRContext> ground_task_records(Task<LiftedTag>& lifted_task,
                                                           const GroundTaskInstantiationOptions& options,
                                                           const std::shared_ptr<formalism::Repository>& repository,
                                                           formalism::Builder& builder,
                                                           urd::builder<formalism::Task<GroundTag>, formalism::Repository>& ground_task)
{
    /**
     * Execute datalog program.
     */

    auto ground_program = GroundTaskProgram(lifted_task.formalism_task());
    auto workspace = datalog::ProgramWorkspace<LiftedTag>(ground_program.datalog_program());
    auto ctx = datalog::ProgramExecutionContext(workspace);
    datalog::compute_model(ctx);

    // The reachable fluent atoms, and the derived ones: the task's derived atoms and the program's applicability and
    // effect atoms.
    const auto& fluent_fact_sets = workspace.facts.fact_sets.get<formalism::FluentTag>();
    const auto& derived_fact_sets = workspace.facts.fact_sets.get<formalism::DerivedTag>();
    /**
     * Create basic structures of task
     */

    const auto& planning_task = lifted_task.formalism_task();
    const auto& planning_domain = planning_task.domain();

    auto task = planning_task.task();

    auto grounding_context = formalism::GroundingContext { builder, *repository };

    ground_task.name = task.name();
    ground_task.requirements.clear();
    for (const auto requirement : task.requirements())
        ground_task.requirements.push_back(requirement);
    ground_task.domain = task.domain();
    for (const auto predicate : task.derived_predicates())
        ground_task.derived_predicates.push_back(urd::copy(predicate, *repository, builder));
    for (const auto object : task.objects())
        ground_task.objects.push_back(urd::copy(object, *repository, builder));

    auto initial_atoms = formalism::AtomViewList<GroundTag, formalism::FluentTag> {};
    for (const auto atom : task.atoms<formalism::FluentTag>())
        initial_atoms.push_back(repository->view(urd::copy(atom, *repository, builder)));

    /**
     * Create ground atoms
     */

    /// The derived bindings: those of the task's derived predicates and of the program's own (applicability, effects).
    const auto for_each_predicate_binding = [&](auto&& f)
    {
        for (const auto binding : datalog::rows(derived_fact_sets))
            f(binding);
    };

    auto fluent_atoms = formalism::AtomViewList<GroundTag, formalism::FluentTag> {};
    auto derived_atoms = formalism::AtomViewList<GroundTag, formalism::DerivedTag> {};
    {
        // The program adds no fluent predicates; its derived ones follow the task's (dense indices).
        const auto num_derived_predicates = num_task_derived_predicates(task);
        for (const auto binding : datalog::rows(fluent_fact_sets))
        {
            auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::FluentTag>>(builder);
            atom->row = urd::copy(binding, *repository, builder);
            fluent_atoms.push_back(repository->insert(*atom, builder).first);
        }
        for (const auto binding : datalog::rows(derived_fact_sets))
        {
            if (binding.relation().index().value < num_derived_predicates)
            {
                auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::DerivedTag>>(builder);
                atom->row = urd::copy(binding, *repository, builder);
                derived_atoms.push_back(repository->insert(*atom, builder).first);
            }
        }
    }
    std::sort(fluent_atoms.begin(), fluent_atoms.end());
    std::sort(derived_atoms.begin(), derived_atoms.end());

    auto fluent_atoms_set = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>(fluent_atoms.begin(), fluent_atoms.end());
    auto derived_atoms_set = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>(derived_atoms.begin(), derived_atoms.end());

    // std::cout << "Fluent atoms:" << std::endl;
    // std::cout << fluent_atoms << std::endl;
    // std::cout << "Derived atoms:" << std::endl;
    // std::cout << derived_atoms << std::endl;

    auto fdr_context = std::shared_ptr<formalism::FDRContext> { nullptr };

    if (options.disable_invariant_synthesis)
    {
        fdr_context = std::make_shared<formalism::FDRContext>(fluent_atoms, repository);
    }
    else
    {
        auto added = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>> {};
        const auto add_literal = [&](const auto& literal)
        {
            if (literal.polarity())
                added.insert(repository->view(urd::copy(literal.atom(), *repository, builder)));
        };
        for (const auto timed_literal : task.timed_literals())
            for (const auto fact : timed_literal.add_facts())
                if (const auto atom = fact.atom())
                    added.insert(repository->view(urd::copy(*atom, *repository, builder)));
        for (const auto outcome : task.initial_outcomes())
            for (const auto literal : outcome.literals())
                add_literal(literal);
        const auto mutex_groups = choose_mutex_groups(planning_domain, *repository, initial_atoms, fluent_atoms, options.invariant_order, added);
        fdr_context = std::make_shared<formalism::FDRContext>(mutex_groups, repository);
    }

    auto static_atoms = urd::Store<urd::sequence<urd::index<formalism::Atom<GroundTag, formalism::StaticTag>>>, urd::flat>();  // the static state's
    for (const auto atom : task.atoms<formalism::StaticTag>())
    {
        const auto copied = repository->view(urd::copy(atom, *repository, builder));
        urd::append(ground_task.static_atoms, copied);
        static_atoms.push_back(copied.index());
    }
    for (const auto atom : fluent_atoms)
        ground_task.fluent_atoms.push_back(urd::copy(atom, *repository, builder));
    for (const auto atom : derived_atoms)
        ground_task.derived_atoms.push_back(urd::copy(atom, *repository, builder));
    auto static_fterm_values = urd::Store<urd::sequence<urd::index<formalism::FunctionTermValue<GroundTag, formalism::StaticTag>>>, urd::flat>();
    for (const auto fterm_value : task.fterm_values<formalism::StaticTag>())
    {
        const auto copied = repository->view(urd::copy(fterm_value, *repository, builder));
        urd::append(ground_task.static_fterm_values, copied);
        static_fterm_values.push_back(copied.index());
    }
    for (const auto fterm_value : task.fterm_values<formalism::FluentTag>())
        ground_task.fluent_fterm_values.push_back(urd::copy(fterm_value, *repository, builder));
    if (const auto fterm_value = task.total_cost_fterm_value(); fterm_value.has_value())
        ground_task.total_cost_fterm_value = urd::copy(*fterm_value, *repository, builder);
    if (task.metric())
        ground_task.metric = urd::copy(task.metric().value(), *repository, builder);
    for (const auto axiom : task.axioms())
        ground_task.axioms.push_back(urd::copy(axiom, *repository, builder));
    for (const auto outcome : task.initial_outcomes())
        ground_task.initial_outcomes.push_back(urd::copy(outcome, *repository, builder));
    ground_task.goal_reward = task.goal_reward();

    /// --- Create FDR timed literals: an atom no mutex group holds (one only a timed literal deletes) gets its own variable.
    for (const auto timed_literal : task.timed_literals())
    {
        const auto ground_fact = [&](const auto& fact)
        {
            const auto ground = fdr_context->fact(repository->view(urd::copy(fact.atom().value(), *repository, builder)));
            return urd::data<formalism::FDRFact<formalism::FluentTag>>(ground.variable().index(), ground.value());
        };
        auto record = formalism::checkout<formalism::TimedLiteral>(builder);
        record->time = timed_literal.time();
        for (const auto fact : timed_literal.add_facts())
            urd::append(record->add_facts, ground_fact(fact));
        for (const auto fact : timed_literal.del_facts())
            urd::append(record->del_facts, ground_fact(fact));
        urd::append(ground_task.timed_literals, repository->insert(*record, builder));
    }

    /// --- Create FDR variables
    for (const auto variable : fdr_context->variables())
        urd::append(ground_task.fluent_variables, variable);

    /// --- Create FDR fluent facts
    for (const auto atom : task.atoms<formalism::FluentTag>())
        if (const auto fact = std::as_const(*fdr_context).fact(repository->view(urd::copy(atom, *repository, builder))))
            urd::append(ground_task.fluent_facts, urd::data<formalism::FDRFact<formalism::FluentTag>>(fact->variable().index(), fact->value()));

    const auto static_state = StaticState(urd::resolve(static_atoms, *repository), urd::resolve(static_fterm_values, *repository));

    /// --- Create FDR goal
    const auto goal_or_nullopt =
        create_ground_fdr_conjunctive_condition(task.goal(), fluent_atoms_set, derived_atoms_set, static_state, *fdr_context, grounding_context);
    if (goal_or_nullopt.has_value())
        ground_task.goal = *goal_or_nullopt;
    else
        return nullptr;

    /// --- Create FDR actions and axioms

    auto fluent_assign = urd::Store<urd::map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>> {};
    auto derived_assign = urd::Store<urd::map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>> {};

    // The atoms of the effect predicates are the relaxed reachable groundings of the conditional effects.
    auto effect_atom_index = EffectAtomIndex(ground_program.predicate_to_action_mapping(),
                                             ground_program.conditional_effect_to_predicate_mapping(),
                                             workspace.facts.fact_sets.get<formalism::DerivedTag>(),
                                             *workspace.workspace_repository);

    for_each_predicate_binding(
        [&](const auto binding)
        {
            const auto& mapping = ground_program.predicate_to_action_mapping();

            if (const auto it = mapping.find(binding.relation()); it != mapping.end())
            {
                const auto action = it->second;

                workspace.binding.clear();
                for (const auto object : binding.template get<urd::index<formalism::Object>>())
                    workspace.binding.push_back(object);

                auto grounder_context = formalism::GroundingContext { workspace.planning_builder, *repository, workspace.binding };

                const auto grounded = ground_pruned(
                    action,
                    fluent_atoms_set,
                    derived_atoms_set,
                    [&](auto effect, auto&& apply) { effect_atom_index.for_each_effect_binding(action, effect, grounder_context.binding(), apply); },
                    static_state,
                    grounder_context,
                    *fdr_context);

                if (!grounded.has_value())
                    return;

                const auto ground_action = *grounded;

                assert(is_statically_applicable(ground_action, static_state));

                if (is_consistent(ground_action, fluent_assign, derived_assign))
                {
                    ground_task.ground_actions.push_back(ground_action.index());
                }
            }
        });

    /// --- Ground Axioms

    for_each_predicate_binding(
        [&](const auto binding)
        {
            const auto& mapping = ground_program.predicate_to_axiom_mapping();

            if (const auto it = mapping.find(binding.relation()); it != mapping.end())
            {
                workspace.binding.clear();
                for (const auto object : binding.template get<urd::index<formalism::Object>>())
                    workspace.binding.push_back(object);

                auto grounder_context = formalism::GroundingContext { workspace.planning_builder, *repository, workspace.binding };

                for (const auto axiom : it->second)
                {
                    const auto ground_axiom_or_nullopt =
                        ground_pruned(axiom, fluent_atoms_set, derived_atoms_set, static_state, grounder_context, *fdr_context);

                    if (!ground_axiom_or_nullopt.has_value())
                        continue;

                    const auto& ground_axiom = ground_axiom_or_nullopt.value();

                    assert(is_statically_applicable(ground_axiom, static_state));

                    if (is_consistent(ground_axiom, fluent_assign, derived_assign))
                    {
                        urd::append(ground_task.ground_axioms, ground_axiom);
                    }
                }
            }
        });

    return fdr_context;
}
}

GroundTaskInstantiationResult instantiate_ground_task(Task<LiftedTag>& lifted_task,  //
                                                      const GroundTaskInstantiationOptions& options)
{
    const auto& planning_task = lifted_task.formalism_task();
    auto repository = std::make_shared<formalism::Repository>(planning_task.domain().repository().get());
    auto builder = formalism::Builder();
    auto ground_task = formalism::checkout<formalism::Task<GroundTag>>(builder);

    auto fdr_context = ground_task_records(lifted_task, options, repository, builder, *ground_task);
    if (!fdr_context)
        return GroundTaskInstantiationResult { nullptr, GroundTaskInstantiationStatus::PROVEN_UNSOLVABLE };

    return GroundTaskInstantiationResult { std::make_shared<Task<GroundTag>>(formalism::PlanningTask<GroundTag>(repository->insert(*ground_task, builder).first,
                                                                                                                std::move(fdr_context),
                                                                                                                repository,
                                                                                                                planning_task.domain(),
                                                                                                                planning_task.path())),
                                           GroundTaskInstantiationStatus::SUCCESS };
}
}
