// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/formalism/row_view.hpp>
//

#include "effect_nodes.hpp"
#include "temporal_transitions.hpp"
#include "tyr/datalog/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/applicability_lifted.hpp"
#include "tyr/planning/successors/firing.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <urd/elements/children.hpp>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat_containers.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

namespace
{

/// The value of `fterm` in the successor being built so far (its numeric storage's: NaN where it has no number), read
/// through its numeric storage's view in the parent state's repository.
template<TaskKind Kind>
ygg::float_t value_so_far(const UnextendedStateBuilder<Kind>& successor,
                          const StateContext<Kind>& state_context,
                          urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm)
{ return NumericStorageBuilderView<Kind>(&urd::built(successor.numeric_storage), &state_context.numeric_storage().context()).get(fterm); }

/// Collects the firing ground conditional effect `cond_effect` into `fired`: its facts, its numeric effects with their
/// operands read in `state`, its total-cost effect. False where its numeric effects conflict with those collected before
/// (`families`) or one is undefined.
template<TaskKind StateKind>
bool collect_effect(formalism::ConditionalEffectView<GroundTag> cond_effect,
                    formalism::Binder<GroundTag> binder,
                    const ExtendedStateContext<StateKind>& state,
                    FiredEffects& fired,
                    formalism::EffectFamilyList& families)
{
    const auto effect = cond_effect.effect();
    if (!is_applicable(effect, state, families))
        return false;

    for_each_fact(cond_effect,
                  binder,
                  [&](urd::data<formalism::FDRFact<formalism::FluentTag>> fact, bool adds) { adds ? fired.add_add(fact) : fired.add_delete(fact); });

    for (const auto numeric_effect : effect.numeric_effects())
        fired.add_numeric(FiredNumericEffect { numeric_effect.fterm().index(), numeric_effect.operation(), evaluate(numeric_effect.fexpr(), state) });
    if (const auto total_cost = effect.total_cost_effect(); total_cost.has_value())
        fired.add_cost(FiredCostEffect { total_cost->operation(), evaluate(total_cost->fexpr(), state) });
    return true;
}

/// collect_effect of a firing lifted conditional effect whose variables the binder's grounder binding extends: its atoms
/// and function terms grounded in it.
bool collect_effect(formalism::ConditionalEffectView<LiftedTag> cond_effect,
                    formalism::Binder<LiftedTag> binder,
                    const ExtendedStateContext<LiftedTag>& state,
                    FiredEffects& fired,
                    formalism::EffectFamilyList& families)
{
    auto& grounder = *binder.grounder;
    const auto context = context_of(state, binder);
    const auto effect = cond_effect.effect();
    if (!is_applicable(effect, context, families))
        return false;

    for_each_fact(cond_effect,
                  binder,
                  [&](urd::data<formalism::FDRFact<formalism::FluentTag>> fact, bool adds) { adds ? fired.add_add(fact) : fired.add_delete(fact); });

    for (const auto numeric_effect : effect.numeric_effects())
    {
        // Sequenced: both grounding and evaluation mutate the grounder, and argument evaluation order is unspecified (gcc
        // and clang disagree). Evaluating first keeps the historical (gcc, right-to-left) index assignment order.
        const auto operand = evaluate(numeric_effect.fexpr(), context);
        const auto fterm = ground(numeric_effect.fterm(), grounder).first.index();
        fired.add_numeric(FiredNumericEffect { fterm, numeric_effect.operation(), operand });
    }
    if (const auto total_cost = effect.total_cost_effect(); total_cost.has_value())
        fired.add_cost(FiredCostEffect { total_cost->operation(), evaluate(total_cost->fexpr(), context) });
    return true;
}

/// Calls `apply(effect)` for each binding in which an effect of `effects` (each in its action binding) or of the picked
/// outcomes fires, as `for_each_firing_binding` gives them; a picked outcome's only where the binding extends the pick's.
template<TaskKind Kind, typename Apply>
void for_each_firing_effect(std::span<const BoundEffects<Kind>> effects,
                            std::span<const BoundPick<Kind>> picks,
                            formalism::Binder<Kind> binder,
                            ForEachFiringBinding<Kind> for_each_firing_binding,
                            Apply apply)
{
    for (const auto& part : effects)
    {
        bind(binder, part.binding);
        std::visit(
            [&](const auto& elements)
            {
                for_each_node(
                    elements,
                    [&](auto effect) { apply(effect); },
                    [&](typename EffectNodes<Kind>::Effect node) { for_each_firing_binding(part.action, node, [&] { apply(effect_of(node)); }); });
            },
            part.effects);
    }
    for (const auto& pick : picks)
    {
        // The pick's action binding (its prefix; empty for a ground action).
        bind(binder, pick.binding.first(binding_arity(pick.action)));
        const auto apply_in_pick = [&](formalism::ConditionalEffectView<Kind> effect)
        {
            if (extends(binder, pick.binding))
                apply(effect);
        };
        for_each_node(pick.effects,
                      apply_in_pick,
                      [&](typename EffectNodes<Kind>::Effect node) { for_each_firing_binding(pick.action, node, [&] { apply_in_pick(effect_of(node)); }); });
    }
}

template<TaskKind Kind>
void apply_fact_effects(const StateRepository<Kind>& repository, const FiredEffects& fired, UnextendedStateBuilder<Kind>& state)
{
    const auto facts = FactStorageBuilderView<Kind>(&urd::built(state.fact_storage), &repository);
    for (const auto fact : fired.deletes())
        if (facts.get(fact.variable) == fact.value)
            state.set(fact.variable, formalism::FDRValue::none());
    for (const auto fact : fired.adds())
        state.set(fact);
}

/// Writes the exact changes of `successor` relative to `parent` at the variables and function terms `fired` writes into
/// `delta` (a write need not change anything).
template<TaskKind Kind>
void compute_touched_delta(const StateContext<Kind>& parent, const StateContext<Kind>& successor, const FiredEffects& fired, StateDelta& delta)
{
    delta.clear();

    for (const auto& facts : { &fired.deletes(), &fired.adds() })
        for (const auto fact : *facts)
            delta.fluents.push_back(
                StateDelta::FluentChange { fact.variable, parent.fact_storage().get(fact.variable), successor.fact_storage().get(fact.variable) });
    std::ranges::sort(delta.fluents, {}, [](const auto& change) { return change.variable.value; });
    delta.fluents.erase(std::ranges::unique(delta.fluents, {}, [](const auto& change) { return change.variable.value; }).begin(), delta.fluents.end());
    erase_if(delta.fluents, [](const auto& change) { return change.from == change.to; });

    for (const auto& effect : fired.numerics())
        delta.numerics.push_back(
            StateDelta::NumericChange { effect.fterm, parent.numeric_storage().get(effect.fterm), successor.numeric_storage().get(effect.fterm) });
    std::ranges::sort(delta.numerics, {}, [](const auto& change) { return change.fterm.value; });
    delta.numerics.erase(std::ranges::unique(delta.numerics, {}, [](const auto& change) { return change.fterm.value; }).begin(), delta.numerics.end());
    erase_if(delta.numerics, [](const auto& change) { return urd::EqualTo<ygg::float_t> {}(change.from, change.to); });
}

}  // namespace

template<TaskKind StateKind, TaskKind Kind>
bool collect(std::span<const BoundEffects<Kind>> effects,
             std::span<const BoundPick<Kind>> picks,
             const ExtendedStateContext<StateKind>& state,
             formalism::Binder<Kind> binder,
             ForEachFiringBinding<Kind> for_each_firing_binding,
             FiredEffects& fired,
             formalism::EffectFamilyList& families)
{
    fired.clear();
    families.clear();
    auto valid = true;
    for_each_firing_effect(effects,
                           picks,
                           binder,
                           for_each_firing_binding,
                           [&](auto cond_effect)
                           {
                               if (valid && !collect_effect(cond_effect, binder, state, fired, families))
                                   valid = false;
                           });
    return valid;
}

template<TaskKind StateKind>
bool collect(formalism::ActionVariantView<GroundTag> action,
             const ExtendedStateContext<StateKind>& state,
             FiredEffects& fired,
             formalism::EffectFamilyList& families)
{
    fired.clear();
    families.clear();
    for (const auto cond_effect : formalism::effects_of(action))
        if (is_applicable(cond_effect.condition(), state) && !collect_effect(cond_effect, formalism::Binder<GroundTag> {}, state, fired, families))
            return false;
    return true;
}

bool collect(MappedEffects effects,
             const ExtendedStateContext<LiftedTag>& state,
             formalism::Binder<LiftedTag> binder,
             ForEachEffectBinding for_each_effect_binding,
             FiredEffects& fired,
             formalism::EffectFamilyList& families)
{
    fired.clear();
    families.clear();
    auto valid = true;
    for (const auto effect : effects.unconditional)
        if (valid && !collect_effect(effect, binder, state, fired, families))
            valid = false;
    for (const auto& node : effects.conditional)
        for_each_effect_binding(node,
                                [&]
                                {
                                    if (valid && !collect_effect(node.effect, binder, state, fired, families))
                                        valid = false;
                                });
    return valid;
}

template<TaskKind Kind>
Accumulators apply_fired_effects(const StateContext<Kind>& parent, const FiredEffects& fired, UnextendedStateBuilder<Kind>& successor)
{
    auto accumulators = parent.accumulators();

    // The successor's contents are its parent's with the effects.
    successor.assign_contents(parent);

    // Each numeric effect on the successor's value so far, its operand read in the parent: several additive (or several
    // multiplicative) effects on one function term combine, in any order.
    for (const auto& effect : fired.numerics())
        successor.set(effect.fterm, formalism::apply(effect.operation, value_so_far(successor, parent, effect.fterm), effect.operand));
    // Only total-cost an effect increases (PDDL: total-time is the plan's duration).
    for (const auto& effect : fired.costs())
        accumulators.total_cost = formalism::apply(effect.operation, accumulators.total_cost, effect.operand);
    // A task without a metric costs one per transition.
    if (!parent.task().task().metric().has_value())
        ++accumulators.total_cost;

    const auto& repository = parent.fact_storage().context();
    apply_fact_effects(repository, fired, successor);

    compute_touched_delta(parent, StateContext<Kind> { repository, successor }, fired, successor.delta);
    return accumulators;
}

namespace
{
/// Whether `goal`, which holds in the state of `context`, holds after each of the timed initial literals still to come.
template<TaskKind Kind>
bool outlasts_timed_literals(formalism::ConjunctiveConditionView<GroundTag> goal, const StateContext<Kind>& context, AxiomEvaluator<Kind>& axioms)
{
    const auto literals = context.task().task().timed_literals();
    auto next = context.timeline().next_timed_literal();
    if (next.value == literals.size())
        return true;

    const auto& repository = context.fact_storage().context();
    auto scratch = repository.state_builder();
    scratch->assign_contents(context);
    auto fired = FiredEffects {};
    for (; next.value < literals.size(); ++next.value)
    {
        collect_timed_literals(literals[next.value], fired);
        apply_fact_effects(repository, fired, *scratch);
        if (!is_dynamically_applicable(goal, UnextendedStateBuilderView<Kind>(scratch.get(), &repository), context.accumulators(), axioms))
            return false;
    }
    return true;
}
}

template<TaskKind Kind>
bool reaches_goal(formalism::ConjunctiveConditionView<GroundTag> goal, const ExtendedStateContext<Kind>& context, AxiomEvaluator<Kind>& axioms)
{ return std::ranges::empty(context.timeline().open()) && is_dynamically_applicable(goal, context) && outlasts_timed_literals<Kind>(goal, context, axioms); }

template<TaskKind Kind>
bool reaches_goal(formalism::ConjunctiveConditionView<GroundTag> goal, const StateContext<Kind>& context, AxiomEvaluator<Kind>& axioms)
{
    assert(std::ranges::empty(goal.literals(formalism::DerivedTag {})));
    return std::ranges::empty(context.timeline().open()) && is_unextended_part_applicable(goal, context) && outlasts_timed_literals(goal, context, axioms);
}

template bool reaches_goal(formalism::ConjunctiveConditionView<GroundTag>, const ExtendedStateContext<GroundTag>&, AxiomEvaluator<GroundTag>&);
template bool reaches_goal(formalism::ConjunctiveConditionView<GroundTag>, const ExtendedStateContext<LiftedTag>&, AxiomEvaluator<LiftedTag>&);
template bool reaches_goal(formalism::ConjunctiveConditionView<GroundTag>, const StateContext<GroundTag>&, AxiomEvaluator<GroundTag>&);
template bool reaches_goal(formalism::ConjunctiveConditionView<GroundTag>, const StateContext<LiftedTag>&, AxiomEvaluator<LiftedTag>&);

template bool collect(std::span<const BoundEffects<GroundTag>>,
                      std::span<const BoundPick<GroundTag>>,
                      const ExtendedStateContext<GroundTag>&,
                      formalism::Binder<GroundTag>,
                      ForEachFiringBinding<GroundTag>,
                      FiredEffects&,
                      formalism::EffectFamilyList&);
template bool collect(std::span<const BoundEffects<GroundTag>>,
                      std::span<const BoundPick<GroundTag>>,
                      const ExtendedStateContext<LiftedTag>&,
                      formalism::Binder<GroundTag>,
                      ForEachFiringBinding<GroundTag>,
                      FiredEffects&,
                      formalism::EffectFamilyList&);
template bool collect(std::span<const BoundEffects<LiftedTag>>,
                      std::span<const BoundPick<LiftedTag>>,
                      const ExtendedStateContext<LiftedTag>&,
                      formalism::Binder<LiftedTag>,
                      ForEachFiringBinding<LiftedTag>,
                      FiredEffects&,
                      formalism::EffectFamilyList&);
template bool collect(formalism::ActionVariantView<GroundTag>, const ExtendedStateContext<GroundTag>&, FiredEffects&, formalism::EffectFamilyList&);
template bool collect(formalism::ActionVariantView<GroundTag>, const ExtendedStateContext<LiftedTag>&, FiredEffects&, formalism::EffectFamilyList&);
template Accumulators apply_fired_effects(const StateContext<GroundTag>&, const FiredEffects&, UnextendedStateBuilder<GroundTag>&);
template Accumulators apply_fired_effects(const StateContext<LiftedTag>&, const FiredEffects&, UnextendedStateBuilder<LiftedTag>&);
}
