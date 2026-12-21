// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "grounder.hpp"

#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/datalog/solver.hpp"
#include "tyr/datalog/stepper.hpp"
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
#include "tyr/formalism/planning/timed_effect_view.hpp"
#include "tyr/formalism/planning/timed_literal_builder.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/programs/lifted/ground.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/static_state.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <algorithm>
#include <cstddef>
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

using Context = formalism::GroundingContext<formalism::Builder, formalism::Repository>;
using Objects = urd::Store<urd::sequence<urd::index<formalism::Object>>>;

/// The ground choice record of a choice node in environment E; none where E has no such choices.
template<typename Choice, EnvironmentTag E>
struct GroundShape
{
};

template<formalism::OneOfEnvironment E>
struct GroundShape<MappingOneOf, E>
{
    using type = formalism::OneOfEffect<GroundTag, E>;
};

template<ChanceEnvironment E>
struct GroundShape<MappingProbabilistic, E>
{
    using type = formalism::ProbabilisticEffect<GroundTag, E>;
};

void set_binding(Context& context, const Objects& objects)
{
    auto& binding = context.binding();
    binding.clear();
    for (const auto object : objects)
        binding.push_back(object);
}

/// Calls `apply(effect)` with each effect of `node` (an action's, a snap's or an outcome's own) for each binding in which
/// it fires: an unconditional one once, in the context's binding.
template<typename Node, typename Apply>
void for_each_firing_effect(const Node& node, EffectFiring fire, Apply&& apply)  // NOLINT(cppcoreguidelines-missing-std-forward)
{
    for (const auto effect : node.unconditional)
        apply(effect);
    for (const auto& effect : node.conditional)
        fire(effect, [&] { apply(effect.effect); });
}

/// Calls `f()` for each binding in which an effect of `outcome` or of its nested choices fires, each enumerated from
/// `action_binding`.
template<typename F>
void for_each_firing_binding(const MappingOutcome& outcome, const Objects& action_binding, Context& context, EffectFiring fire, F& f)
{
    set_binding(context, action_binding);
    for_each_firing_effect(outcome,
                           fire,
                           [&](auto /*effect*/)
                           {
                               f();
                               set_binding(context, action_binding);
                           });
    for (const auto& choice : outcome.choices)
        std::visit(
            [&](const auto& nested)
            {
                for (const auto& nested_outcome : nested.outcomes)
                    for_each_firing_binding(nested_outcome, action_binding, context, fire, f);
            },
            choice);
}

template<NatureEnvironment E, typename Out>
void ground_choices(const urd::Store<urd::sequence<MappingChoice>>& choices,
                    const Objects& enclosing,
                    std::size_t action_arity,
                    Context& context,
                    ConditionGrounder ground_condition,
                    EffectGrounder ground_effect,
                    EffectFiring fire,
                    Out& out);

/// Grounds `choice`, as Shape, for each binding of its variables (as ground_choices says), appending it to `out`.
template<NatureEnvironment E, typename Shape, typename Choice, typename Out>
void ground_choice(const Choice& choice,
                   const Objects& enclosing,
                   std::size_t action_arity,
                   Context& context,
                   ConditionGrounder ground_condition,
                   EffectGrounder ground_effect,
                   EffectFiring fire,
                   Out& out)
{
    using OutcomeEffects = urd::Store<urd::sequence<urd::Store<urd::sequence<formalism::ConditionalEffectView<GroundTag>>>>>;

    auto& binding = context.binding();
    // Effect bindings are enumerated per action binding; those of other enclosing bindings are skipped.
    const auto extends_enclosing = [&]
    {
        for (std::size_t i = action_arity; i < enclosing.size(); ++i)
            if (binding[i] != enclosing[i])
                return false;
        return true;
    };
    const auto action_binding = Objects(enclosing.begin(), enclosing.begin() + static_cast<std::ptrdiff_t>(action_arity));
    const auto choice_arity = action_arity + choice.arity;
    const auto& outcomes = choice.outcomes;

    // The ground effects of each outcome per choice binding, in the order of the bindings' objects: a choice binding is
    // drawn where an effect of its outcomes (or of their nested choices) fires.
    auto groups = urd::Store<urd::map<Objects, OutcomeEffects>, urd::sorted> {};
    const auto group = [&]() -> OutcomeEffects&
    {
        auto prefix = Objects();
        for (std::size_t i = 0; i < choice_arity; ++i)
            prefix.push_back(binding[i]);
        return groups.try_emplace(std::move(prefix), outcomes.size()).first->second;
    };
    for (std::size_t o = 0; o < outcomes.size(); ++o)
    {
        const auto& outcome = outcomes[o];
        set_binding(context, action_binding);
        for_each_firing_effect(outcome,
                               fire,
                               [&](formalism::ConditionalEffectView<LiftedTag> lifted)
                               {
                                   if (extends_enclosing())
                                       if (const auto ground = ground_effect(lifted))
                                           urd::append(group()[o], *ground);
                                   set_binding(context, action_binding);
                               });
        auto register_binding = [&]
        {
            if (extends_enclosing())
                static_cast<void>(group());
        };
        for (const auto& nested_choice : outcome.choices)
            std::visit(
                [&](const auto& nested)
                {
                    for (const auto& nested_outcome : nested.outcomes)
                        for_each_firing_binding(nested_outcome, action_binding, context, fire, register_binding);
                },
                nested_choice);
    }

    for (const auto& [choice_binding, outcome_effects] : groups)
    {
        set_binding(context, choice_binding);
        const auto condition = ground_condition(choice.condition);
        if (!condition)
            continue;

        auto ground = formalism::checkout<Shape>(context.builder());
        ground->condition = *condition;
        auto changes = false;
        for (std::size_t o = 0; o < outcomes.size(); ++o)
        {
            auto outcome = formalism::checkout<formalism::Outcome<GroundTag, E>>(context.builder());
            for (const auto effect : outcome_effects[o])
                urd::append(outcome->effects, effect);
            ground_choices<E>(outcomes[o].choices, choice_binding, action_arity, context, ground_condition, ground_effect, fire, outcome->choices);
            changes = changes || !outcome->effects.empty() || !outcome->choices.empty();
            urd::append(ground->outcomes, context.destination().insert(*outcome, context.builder()).first);
        }
        if (!changes)
            continue;
        if constexpr (std::same_as<Choice, MappingProbabilistic>)
            for (const auto probability : choice.probabilities)
                ground->probabilities.push_back(probability);
        urd::append(out, formalism::Choice<GroundTag, E>(context.destination().insert(*ground, context.builder()).first.index()));
    }
}

/// Grounds `choices` (an action's, or an outcome's) for each binding of their variables, extending `enclosing` (the action
/// binding followed by the objects of the enclosing choices' variables), in which an effect of one of their outcomes (or of
/// their nested choices) fires; appends each ground choice to `out`. A ground choice whose condition is pruned or whose
/// outcomes are all empty changes nothing and is dropped; empty outcomes of the others are kept (nature may pick them).
/// The context's binding holds `enclosing` before and after.
// ponytail: a nested choice re-enumerates its effects' bindings per enclosing binding (quadratic in nested fan-out); group
// once by the full prefix if nested choices ever get wide.
template<NatureEnvironment E, typename Out>
void ground_choices(const urd::Store<urd::sequence<MappingChoice>>& choices,
                    const Objects& enclosing,
                    std::size_t action_arity,
                    Context& context,
                    ConditionGrounder ground_condition,
                    EffectGrounder ground_effect,
                    EffectFiring fire,
                    Out& out)
{
    for (const auto& element : choices)
        std::visit(
            [&]<typename Choice>(const Choice& choice)
            {
                // The mapping of an action of environment E holds only E's choices.
                if constexpr (requires { typename GroundShape<Choice, E>::type; })
                    ground_choice<E,
                                  typename GroundShape<Choice, E>::type>(choice, enclosing, action_arity, context, ground_condition, ground_effect, fire, out);
            },
            element);
    set_binding(context, enclosing);
}

/// The ground action of `element` (an action, or a durative action's start or end) and its mapping node `mapped`, for its
/// binding `binding`: none where its condition is pruned or, unless `instant` (a durative action's start or end, which
/// opens or closes the action whatever it changes), it changes nothing.
template<EnvironmentTag E>
std::optional<formalism::ActionView<GroundTag, E>> ground_snap_action(formalism::ActionView<LiftedTag, E> element,
                                                                      const MappingAction& mapped,
                                                                      formalism::ActionRowView binding,
                                                                      bool instant,
                                                                      Context& context,
                                                                      ConditionGrounder ground_condition,
                                                                      EffectGrounder ground_effect,
                                                                      EffectFiring fire)
{
    auto action = formalism::checkout<formalism::Action<GroundTag, E>>(context.builder());

    action->row = binding.index();

    const auto condition = ground_condition(element.condition());
    if (!condition)
        return std::nullopt;

    action->condition = *condition;

    for_each_firing_effect(mapped,
                           fire,
                           [&](formalism::ConditionalEffectView<LiftedTag> lifted)
                           {
                               if (const auto ground = ground_effect(lifted))
                                   urd::append(action->effects, *ground);
                           });
    auto changes = !action->effects.empty();
    if constexpr (NatureEnvironment<E>)
    {
        const auto& action_binding = context.binding();
        ground_choices<E>(mapped.choices,
                          Objects(action_binding.begin(), action_binding.end()),
                          action_binding.size(),
                          context,
                          ground_condition,
                          ground_effect,
                          fire,
                          action->choices);
        changes = changes || !action->choices.empty();
    }
    if (!changes && !instant)
        return std::nullopt;

    return context.destination().insert(*action, context.builder()).first;
}

/// The ground action of the instantaneous action `element` (ground_snap_action, not instant).
template<EnvironmentTag E>
std::optional<formalism::ActionView<GroundTag, E>> ground_snap_actions(formalism::ActionView<LiftedTag, E> element,
                                                                       const MappingActionVariant& mapped,
                                                                       formalism::ActionRowView binding,
                                                                       Context& context,
                                                                       ConditionGrounder ground_condition,
                                                                       EffectGrounder ground_effect,
                                                                       EffectFiring fire)
{ return ground_snap_action(element, std::get<MappingAction>(mapped.action), binding, false, context, ground_condition, ground_effect, fire); }

/// The ground durative action of `element`: its start and end (instant), then the rest; none where either is pruned or its
/// over-all condition is (it can never end).
template<EnvironmentTag E>
std::optional<formalism::DurativeActionView<GroundTag, E>> ground_snap_actions(formalism::DurativeActionView<LiftedTag, E> element,
                                                                               const MappingActionVariant& mapped,
                                                                               formalism::ActionRowView binding,
                                                                               Context& context,
                                                                               ConditionGrounder ground_condition,
                                                                               EffectGrounder ground_effect,
                                                                               EffectFiring fire)
{
    const auto& durative = std::get<MappingDurativeAction>(mapped.action);
    const auto start = ground_snap_action(element.start(), durative.start, binding, true, context, ground_condition, ground_effect, fire);
    const auto end = ground_snap_action(element.end(), durative.end, binding, true, context, ground_condition, ground_effect, fire);
    if (!start || !end)
        return std::nullopt;
    const auto over_all = ground_condition(element.over_all());
    if (!over_all)
        return std::nullopt;

    auto part = formalism::checkout<formalism::DurativeAction<GroundTag, E>>(context.builder());
    part->start = *start;
    part->end = *end;
    formalism::ground_duration_bounds(element.start_bounds(), context, part->start_bounds);
    formalism::ground_duration_bounds(element.end_bounds(), context, part->end_bounds);
    part->over_all = *over_all;
    for (const auto& timed : durative.timed_effects)
        fire(timed.effect,
             [&]
             {
                 const auto start_condition = ground_condition(timed.start_condition);
                 const auto over_all_condition = ground_condition(timed.over_all_condition);
                 const auto effect = ground_effect(timed.effect.effect);
                 if (start_condition && over_all_condition && effect)
                     urd::append(part->timed_effects,
                                 urd::data<formalism::TimedEffect<GroundTag>>(start_condition->index(), over_all_condition->index(), effect->index()));
             });
    return context.destination().insert(*part, context.builder()).first;
}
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

std::optional<formalism::ActionVariantView<GroundTag>> ground_action(formalism::ActionVariantView<LiftedTag> element,
                                                                     const MappingActionVariant& mapped,
                                                                     Context& context,
                                                                     ConditionGrounder ground_condition,
                                                                     EffectGrounder ground_effect,
                                                                     EffectFiring fire)
{
    const auto binding = formalism::ground(element, context).first;
    auto variant = formalism::checkout<formalism::ActionVariant<GroundTag>>(context.builder());
    const auto grounded = std::visit(
        [&](auto action)
        {
            const auto grounded_action = ground_snap_actions(action, mapped, binding, context, ground_condition, ground_effect, fire);
            if (grounded_action)
                variant->variant = grounded_action->index();
            return grounded_action.has_value();
        },
        element.variant());
    if (!grounded)
        return std::nullopt;
    return context.destination().insert(*variant, context.builder()).first;
}

}
