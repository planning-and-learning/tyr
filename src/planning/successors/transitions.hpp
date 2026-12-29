// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_TRANSITIONS_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_TRANSITIONS_HPP_

#include "../added_facts.hpp"
#include "effect_nodes.hpp"
#include "outcome_builder.hpp"
#include "outcome_distributions.hpp"
#include "temporal_transitions.hpp"
#include "transition_workspace.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/effect_binder.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/initial_outcome_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/require_same_task.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/applicability_lifted.hpp"
#include "tyr/planning/successors/firing.hpp"
#include "tyr/planning/successors/successor_generator.hpp"

#include <algorithm>
#include <boost/compat/function_ref.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>

namespace tyr::planning
{

/// The transitions of a successor generator, ground or lifted, written once: a ground action is a lifted one whose
/// binding is empty (formalism::Binder<GroundTag>), so a transition takes the same steps over the same data either way. They work on the
/// generator's Impl (its definition, its TransitionWorkspace `evaluator.transitions`) and a binder (which binding they bind effects in: a transition's, or the
/// monitor's). What only one kind has is its TransitionPolicy, static functions as RPGPolicy's:
///
///   binder(impl), monitor_binder(impl)        a transition's binder, and the one the monitor uses (its own binding)
///   action_of(impl, binding)                  an action binding's action (an open action's row too)
///   bind(binder, row)                         puts an action binding into the binder's binding
///   visit_action(impl, a, f)                  f(node) with the walk's node of a's own effects and choices (a start's;
///                                             effect_nodes.hpp)
///   end_node(impl, a, part), durative_node(impl, a, part)
///                                             the walk's node of a durative action's end, and of the durative action
///   for_each_static_binding(impl, binder, a, e, f)
///                                             f() for each binding of the effect node e's variables its static condition
///                                             allows
///   for_each_firing_binding(impl, binder, a, e, context, apply)
///                                             the bindings in which the effect node e of an applied or started action fires
///   label_binding(binding), intern(impl, b)   its label's binding (none where borrowed), and an interned one (a start)
///   finish(impl, out, node, binding, label)   what an action transition does after it wrote its successor
template<TaskKind Kind, typename Impl>
struct TransitionPolicy;

/**
 * Reading and evaluating in a binding
 */

/// Adds what a condition reads in the binder's binding to `reads`: its facts' FDR variables, its numeric constraints'
/// fluent function terms, and every variable where it has a derived literal.
template<TaskKind Kind>
void add_reads(formalism::ConjunctiveConditionView<Kind> condition, formalism::Binder<Kind> binder, Reads& reads)
{
    for_each_fact(condition,
                  binder,
                  [&](urd::data<formalism::FDRFact<formalism::FluentTag>> fact, bool /*positive*/) { reads.variables.insert(fact.variable); });
    if (!condition.literals(formalism::DerivedTag {}).empty())
        reads.every_variable = true;
    for (const auto constraint : condition.numeric_constraints())
    {
        add_fluent_terms(ground(constraint.left_operand(), binder), reads);
        add_fluent_terms(ground(constraint.right_operand(), binder), reads);
    }
}

/// A duration bound's number in `state`, in the binder's binding.
template<TaskKind Kind, TaskKind StateKind>
ygg::float_t value_of(formalism::FunctionExpressionView<Kind> expression, const ExtendedStateContext<StateKind>& state, formalism::Binder<Kind> binder)
{ return evaluate(expression, context_of(state, binder)); }

/// Whether `condition` holds in `state`, in the binder's binding.
template<TaskKind Kind, TaskKind StateKind>
bool holds(formalism::Binder<Kind> binder, formalism::ConjunctiveConditionView<Kind> condition, const ExtendedStateContext<StateKind>& state)
{ return is_applicable(condition, context_of(state, binder)); }

/// What a transition binds (its label's binding): a ground action, or a lifted action's row.
template<typename Binding, typename Kind>
concept ActionBindingOf = (std::same_as<Kind, GroundTag> && std::same_as<Binding, formalism::ActionVariantView<GroundTag>>)
                          || (std::same_as<Kind, LiftedTag> && formalism::ActionRowViewConcept<Binding>);

/// What a transition's successor is written into: a deterministic one, or one of an environment in which nature acts.
template<typename Out, typename Kind>
concept SuccessorOut = std::same_as<Out, DeterministicOutcome<Kind>> || std::same_as<Out, SuccessorBuilder<NondeterministicTag, Kind>>
                       || std::same_as<Out, SuccessorBuilder<ProbabilisticTag, Kind>> || std::same_as<Out, SuccessorBuilder<GeneralTag, Kind>>;

/// What the stepper records a transition's schedule into: a ScheduleRecorder, or nothing.
template<typename Recording>
concept ScheduleRecording = std::same_as<Recording, NoRecording> || std::same_as<Recording, ScheduleRecorder>;

/**
 * Reads
 */

/// The reads of the effects the node `owner` (an action, or a durative action's start or end) may apply
/// (for_each_effect_node): their conditions, for each binding of their variables (evaluated, whether they fire or not).
template<TaskKind Kind, typename Impl, typename Owner>
void read_effects(Impl& impl, formalism::Binder<Kind> binder, formalism::ActionVariantView<Kind> action, const Owner& owner)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    auto& reads = impl.evaluator.transitions.happening.reads;
    auto fires = [&](formalism::ConditionalEffectView<Kind> effect) { add_reads(effect.condition(), binder, reads); };
    auto query = [&](typename EffectNodes<Kind>::Effect node)
    { Policy::for_each_static_binding(impl, binder, action, node, [&] { add_reads(effect_of(node).condition(), binder, reads); }); };
    for_each_effect_node(owner, fires, query);
}

/// What applying (or starting) `action` reads in the binder's binding: its condition, and its effects' and choices'
/// conditions in each binding of their variables (a start's over-all condition and timed effects: start_transition).
template<TaskKind Kind, typename Impl>
void read_action(Impl& impl, formalism::Binder<Kind> binder, formalism::ActionVariantView<Kind> action)
{
    add_reads(formalism::condition_of(action), binder, impl.evaluator.transitions.happening.reads);
    TransitionPolicy<Kind, Impl>::visit_action(impl, action, [&](const auto& owner) { read_effects<Kind>(impl, binder, action, owner); });
}

/// Throws std::invalid_argument where `node`'s state belongs to another task than the generator's.
template<TaskKind Kind, MadeForTask<Kind> Impl>
void validate_task(const Impl& impl, const NodeBuilderView<Kind>& node)
{ require_same_task<Kind>("SuccessorGenerator: state belongs to a different task.", impl, node.context()); }

/**
 * Ending
 */

/// Whether a positive fluent fact of a condition holds in a state (positive_facts).
template<TaskKind StateKind>
bool holds_now(formalism::FDRFactView<formalism::FluentTag> fact, const ExtendedStateContext<StateKind>& context)
{ return is_applicable<formalism::PositiveTag>(fact, context); }

inline bool holds_now(formalism::LiteralView<LiftedTag, formalism::FluentTag> literal, const ApplicabilityContext& context)
{ return is_applicable(literal, context); }

/// Whether a durative action started now (in the binder's binding) can end, as far as the task tells without a search:
/// each static literal of its over-all and end conditions holds, each positive over-all fact no start effect may add holds
/// now (as the RPG's start rule requires), and each positive fact of its end condition holds now or may be added
/// (`added`). `start_added` is a buffer.
/// ponytail: in a lifted task a predicate's adders stand in for the ground task's relaxed reachability of each atom, and
/// grounding's reachability is from the initial state (a timed initial literal deleting an atom for good comes later).
template<TaskKind Kind, typename Part>
bool can_end(const AddedFacts<Kind>& added, AddedFacts<Kind>& start_added, formalism::Binder<Kind> binder, Part part, const ExtendedStateContext<Kind>& state)
{
    const auto& context = context_of(state, binder);
    const auto end = part.end().condition();
    if (!is_applicable(part.over_all().literals(formalism::StaticTag {}), context) || !is_applicable(end.literals(formalism::StaticTag {}), context))
        return false;
    auto over_all = true;
    for_each_over_all_fact_held_before<Kind>(part, start_added, [&](const auto fact) { over_all = over_all && holds_now(fact, context); });
    return over_all && std::ranges::all_of(positive_facts(end), [&](const auto fact) { return added.may_be_added(fact) || holds_now(fact, context); });
}

/**
 * Open actions
 */

/// Calls `f(durative action)` with the durative action of an open action, `action` (its binding a row of the task's
/// `repository`), its binding the binder's.
template<TaskKind Kind, typename Impl, typename F>
auto with_open(Impl& impl, formalism::Binder<Kind> binder, const formalism::Repository& repository, ActionRowKey action, F&& f)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    const auto row = urd::resolve(action, repository);
    Policy::bind(binder, row);
    return with_running_durative_action(Policy::action_of(impl, row), std::forward<F>(f));
}

/// Puts the binding of the timed effect `enabled` (its open action's `row`, extended by the objects its start recorded)
/// into the binder's binding.
template<TaskKind Kind, typename Impl>
void bind_enabled(formalism::Binder<Kind> binder, formalism::ActionRowView row, const EnabledEffectBuilder& enabled)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    Policy::bind(binder, row);
    for (const auto& object : enabled.objects)
        formalism::extend(binder, std::get<urd::index<formalism::Object>>(object));
}

/// The same, of the timed effect `enabled` as a timeline read gives it.
template<TaskKind Kind, typename Impl>
void bind_enabled(formalism::Binder<Kind> binder, formalism::ActionRowView row, const EnabledEffectChildView& enabled)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    Policy::bind(binder, row);
    for (const auto object : enabled.objects())
        formalism::extend(binder, object.index());
}

/// Whether every open durative action's over-all condition holds in `state` (an outcome's, extended).
template<TaskKind Kind, typename Impl>
bool over_all_conditions_hold(Impl& impl, const ExtendedStateBuilderView<Kind>& state)
{
    const auto binder = TransitionPolicy<Kind, Impl>::binder(impl);
    const auto context = ExtendedStateContext<Kind>(*state.context().task(), state);
    for (const auto open : context.timeline().open())
        if (!with_open<Kind>(impl,
                             binder,
                             *state.context().task()->repository(),
                             urd::held_key(open.action()),
                             [&](auto part) { return holds(binder, part.over_all(), context); }))
            return false;
    return true;
}

/// Whether an end writing `writes` falsifies the over-all condition of `protector` (its positive and negative facts): it
/// adds a fact the condition needs another value of, or one it excludes, or deletes one it needs.
inline bool contradicts(const FiredEffects& writes, const EndFacts& protector)
{
    const auto& positives = protector.positives;
    const auto& negatives = protector.negatives;
    for (const auto& add : writes.adds())
    {
        for (const auto& fact : positives)
            if (add.variable == fact.variable && add.value != fact.value)
                return true;
        for (const auto& fact : negatives)
            if (add.variable == fact.variable && add.value == fact.value)
                return true;
    }
    for (const auto& del : writes.deletes())
        for (const auto& fact : positives)
            if (del.variable == fact.variable && del.value == fact.value)
                return true;
    return false;
}

/// What the end of the open action `open` writes in every state (its effects whose condition reads nothing of it, for each
/// binding of their variables its static condition allows) and its over-all condition's facts, into `out`.
template<TaskKind Kind, typename Impl>
void collect_end_facts(Impl& impl,
                       formalism::Binder<Kind> binder,
                       const formalism::Repository& repository,
                       const ExtendedStateContext<Kind>& state,
                       const OpenActionChildView& open,
                       EndFacts& out)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    auto& writes = out.writes;
    auto& positives = out.positives;
    auto& negatives = out.negatives;
    writes.clear();
    positives.clear();
    negatives.clear();
    const auto action = Policy::action_of(impl, urd::resolve(urd::held_key(open.action()), repository));
    with_open<Kind>(impl,
                    binder,
                    repository,
                    urd::held_key(open.action()),
                    [&](auto part)
                    {
                        for_each_fact(part.over_all(),
                                      binder,
                                      [&](urd::data<formalism::FDRFact<formalism::FluentTag>> fact, bool positive)
                                      { (positive ? positives : negatives).push_back(fact); });
                        auto write = [&](formalism::ConditionalEffectView<Kind> effect)
                        {
                            if (!holds(binder, effect.condition(), state))
                                return;
                            for_each_fact(effect,
                                          binder,
                                          [&](urd::data<formalism::FDRFact<formalism::FluentTag>> fact, bool adds)
                                          { adds ? writes.add_add(fact) : writes.add_delete(fact); });
                        };
                        auto query = [&](typename EffectNodes<Kind>::Effect node)
                        {
                            if (const auto effect = effect_of(node); reads_no_state(effect.condition()))
                                Policy::for_each_static_binding(impl, binder, action, node, [&] { write(effect); });
                        };
                        for_each_node(node_effects(Policy::end_node(impl, action, part)), write, query);
                    });
}

/// Whether the open durative actions of `state` can all still end, as far as pairs of them tell: an open action whose end
/// falsifies another's over-all condition must end after it, so two of them that do so to each other never both end, and
/// one must end no earlier than the earliest end of the other its start allows (start_p - start_e <= max_e - min_p).
template<TaskKind Kind, typename Impl>
bool open_actions_can_end(Impl& impl, const ExtendedStateBuilderView<Kind>& state)
{
    const auto binder = TransitionPolicy<Kind, Impl>::binder(impl);
    const auto context = ExtendedStateContext<Kind>(*state.context().task(), state);
    const auto open = context.timeline().open();
    const auto& repository = *state.context().task()->repository();
    auto& workspace = impl.evaluator.transitions;
    const auto must_end_after = [&](const OpenActionChildView& ender, const OpenActionChildView& protector)
    {
        // The network bounds start_p - start_e from below by -distance(p, e).
        const auto back = context.timeline().network().distance(protector.start(), ender.start());
        const auto max_duration = ender.duration().max;
        if (back.value == formalism::infinity || max_duration.value == formalism::infinity)
            return true;
        const auto slack = ygg::FloatTolerance<ygg::float_t>::tolerance(max_duration.value, 0);
        return -back.value <= max_duration.value - protector.duration().min.value + slack;
    };
    // Each open action's end facts, collected once for this state.
    auto& ends = workspace.end_facts;
    ends.resize(open.size());
    for (std::size_t i = 0; i < open.size(); ++i)
        collect_end_facts<Kind>(impl, binder, repository, context, open[i], ends[i]);
    for (std::size_t i = 0; i < open.size(); ++i)
        for (std::size_t j = i + 1; j < open.size(); ++j)
        {
            const auto i_blocked = contradicts(ends[i].writes, ends[j]);
            const auto j_blocked = contradicts(ends[j].writes, ends[i]);
            if (i_blocked && j_blocked)
                return false;
            if ((i_blocked && !must_end_after(open[i], open[j])) || (j_blocked && !must_end_after(open[j], open[i])))
                return false;
        }
    return true;
}

/// Disables the timed effects of the open actions of `timeline` whose over-all part fails in `source`, the state a
/// transition leaves (the stepper's monitor), in the monitor's own binding: every state an action is open in is left before
/// the action ends. Whether the open actions' over-all conditions hold is the axiom step's to say (applicable).
template<TaskKind Kind, typename Impl>
void monitor_open_actions(Impl& impl, const StateRepository<Kind>& repository, const ExtendedStateContext<Kind>& source, TimelineBuilder& timeline)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    const auto binder = Policy::monitor_binder(impl);
    for (auto& held : timeline.open)
    {
        auto& open = urd::built(held);
        if (open.enabled.empty())
            continue;
        const auto row = urd::resolve(std::get<ActionRowKey>(open.action), *repository.task()->repository());
        with_running_durative_action(Policy::action_of(impl, row),
                                     [&](auto part)
                                     {
                                         const auto timed_effects = part.timed_effects();
                                         erase_if(open.enabled,
                                                  [&](const urd::child<EnabledEffect, StateSymbolRepository>& held_enabled)
                                                  {
                                                      const auto& enabled = urd::built(held_enabled);
                                                      bind_enabled<Kind, Impl>(binder, row, enabled);
                                                      return !holds(binder, timed_effects[enabled.effect.value].over_all_condition(), source);
                                                  });
                                     });
    }
}

/**
 * Transitions
 */

/// Keeps the binder's binding (an action binding) as the objects its effects apply in: the binding changes as their
/// variables are bound.
template<TaskKind Kind, typename Impl>
std::span<const urd::index<formalism::Object>> keep_objects(Impl& impl, formalism::Binder<Kind> binder)
{
    auto& objects = impl.evaluator.transitions.transition_objects;
    objects.clear();
    for (const auto object : formalism::objects(binder))
        objects.push_back(object);
    return std::span<const urd::index<formalism::Object>>(objects);
}

/// Binds the action binding `binding` in the binder's binding: its action's effects, in the objects they apply in.
template<TaskKind Kind, typename Impl, ActionBindingOf<Kind> Binding>
BoundEffects<Kind> bind_action(Impl& impl, formalism::Binder<Kind> binder, Binding binding)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    Policy::bind(binder, binding);
    const auto action = Policy::action_of(impl, binding);
    const auto effects = Policy::visit_action(impl, action, [](const auto& owner) { return node_effects(owner); });
    return BoundEffects<Kind> { action, effects, keep_objects<Kind>(impl, binder) };
}

/// The bindings in which an effect of an applied or started action fires in `context` (the policy's).
template<TaskKind Kind, typename Impl>
auto firing_in(Impl& impl, formalism::Binder<Kind> binder, const ExtendedStateContext<Kind>& context)
{
    return [&impl, binder, &context](formalism::ActionVariantView<Kind> action, typename EffectNodes<Kind>::Effect effect, auto apply)
    { TransitionPolicy<Kind, Impl>::for_each_firing_binding(impl, binder, action, effect, context, apply); };
}

/// The distributions of the choices of the node `owner` (an action, or a durative action's start or end; one outcome for a
/// deterministic one) whose instances fire, as `firing` gives an effect's bindings.
template<TaskKind Kind, typename Impl, typename Owner>
OutcomeRange
outcome_set(Impl& impl, formalism::Binder<Kind> binder, formalism::ActionVariantView<Kind> action, const Owner& owner, ForEachFiringBinding<Kind> firing)
{
    auto& workspace = impl.evaluator.transitions;
    workspace.outcome_distributions.clear();
    workspace.outcome_builder.clear();
    auto own = [&](typename EffectNodes<Kind>::Effect effect, auto apply) { firing(action, effect, apply); };
    return workspace.outcome_builder.build(workspace.outcome_distributions, action, owner, binder, own);
}

/// Whether `binding` applies in `node`'s state: its action's condition holds, and the effects that fire in it neither
/// conflict nor are undefined (FiredEffects: collect).
template<TaskKind Kind, typename Impl, ActionBindingOf<Kind> Binding>
bool binding_applies(Impl& impl, const NodeBuilderView<Kind>& node, const ExtendedStateBuilderView<Kind>& source_state, Binding binding)
{
    auto& workspace = impl.evaluator.transitions;
    const auto binder = TransitionPolicy<Kind, Impl>::binder(impl);
    const auto state_context = state_context_of(node, source_state);
    const auto part = bind_action<Kind>(impl, binder, binding);
    if (!holds(binder, formalism::condition_of(part.action), state_context))
        return false;
    auto firing = firing_in<Kind>(impl, binder, state_context);
    return collect(std::span<const BoundEffects<Kind>>(&part, 1),
                   std::span<const BoundPick<Kind>> {},
                   state_context,
                   binder,
                   ForEachFiringBinding<Kind>(firing),
                   workspace.happening.effects,
                   workspace.families);
}

/// Writes into `out` the successor of `node` by the happening labeled `label`: each joint outcome of `set` applies the
/// workspace's transition parts and its picks for the bindings `firing` gives, then (in a temporal task) adds the
/// happening to the timeline (its reads given, its writes the effects fired); failed where the temporal network
/// becomes inconsistent.
template<TaskKind Kind, typename Impl, typename Label, ScheduleRecording Recording, SuccessorOut<Kind> Out>
void apply_transition(Impl& impl,
                      formalism::Binder<Kind> binder,
                      const StateRepository<Kind>& repository,
                      const ExtendedStateContext<Kind>& context,
                      const Label& label,
                      OutcomeRange set,
                      ForEachFiringBinding<Kind> firing,
                      const TemporalStepper::Kind& temporal,
                      Recording& recording,
                      Out& out)
{
    auto& workspace = impl.evaluator.transitions;
    const auto effects = std::span<const BoundEffects<Kind>>(workspace.transition_parts);
    // The picks with their choice bindings.
    const auto bound = [&](auto picks)
    {
        workspace.outcome_picks.clear();
        for (const auto& pick : picks)
            workspace.outcome_picks.push_back(BoundPick<Kind> { pick.action, pick.effects, workspace.outcome_builder.binding(pick.binding) });
        return std::span<const BoundPick<Kind>>(workspace.outcome_picks);
    };
    // The joint outcome whose fired effects the happening holds (the last one checked): applying it collects them again
    // only where another was checked since.
    const void* collected = nullptr;
    write_successor(
        out,
        repository,
        label,
        workspace.outcome_distributions,
        set,
        [&](auto picks)
        {
            collected = picks.data();
            return collect(effects, bound(picks), context, binder, firing, workspace.happening.effects, workspace.families);
        },
        [&](auto picks, auto& outcome)
        {
            const auto picked = bound(picks);
            return build_outcome(repository,
                                 outcome,
                                 [&](UnextendedStateBuilder<Kind>& state)
                                 {
                                     if (picks.data() != collected)
                                     {
                                         collected = picks.data();
                                         static_cast<void>(collect(effects, picked, context, binder, firing, workspace.happening.effects, workspace.families));
                                     }
                                     auto accumulators = apply_fired_effects(context, workspace.happening.effects, state);
                                     const auto scheduled =
                                         !impl.definition->temporal
                                         || workspace.stepper.add(
                                             urd::built(state.timeline),
                                             repository.template get<StateSymbolRepository>(),
                                             repository.builders(),
                                             context.task().task().timed_literals(),
                                             workspace.happening,
                                             temporal,
                                             accumulators,
                                             [&](TimelineBuilder& timeline) { return monitor_open_actions<Kind>(impl, repository, context, timeline); },
                                             recording);
                                     return Applied { accumulators, scheduled };
                                 });
        });
}

/// A start's enabled timed effects: those whose start part holds now in `state`, for each binding of their variables,
/// with the objects that extend the action binding; each one's start and over-all parts read.
template<TaskKind Kind, typename Impl, EnvironmentTag E>
void enable_timed_effects(Impl& impl,
                          formalism::Binder<Kind> binder,
                          formalism::ActionVariantView<Kind> action,
                          formalism::DurativeActionView<Kind, E> part,
                          const ExtendedStateContext<Kind>& state,
                          TemporalStepper::Start& start)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    auto& workspace = impl.evaluator.transitions;
    auto& happening = workspace.happening;
    workspace.start_enabled.clear();
    const auto timed_effects = part.timed_effects();
    const auto timed_nodes = timed_effects_of(Policy::durative_node(impl, action, part));
    for (std::size_t i = 0; i < timed_effects.size(); ++i)
        Policy::for_each_static_binding(impl,
                                        binder,
                                        action,
                                        node_of(timed_nodes[i]),
                                        [&]
                                        {
                                            const auto timed = timed_effects[i];
                                            add_reads(timed.start_condition(), binder, happening.reads);
                                            add_reads(timed.over_all_condition(), binder, happening.over_all);
                                            if (!holds(binder, timed.start_condition(), state))
                                                return;
                                            const auto extended = formalism::objects(binder);
                                            auto& enabled = workspace.start_enabled.emplace_back();
                                            enabled.effect = TimedEffectPosition(static_cast<TimedEffectPosition::value_type>(i));
                                            for (auto k = binding_arity(action); k < extended.size(); ++k)
                                                enabled.objects.push_back(extended[k]);
                                        });
    start.enabled = std::span<const EnabledEffectBuilder>(workspace.start_enabled);
}

/// The row of the ground action `binding` a transition's label names: its own row.
inline formalism::ActionRowView label_row(formalism::ActionVariantView<GroundTag> binding) { return formalism::row_of(binding); }

/// The row of the lifted action binding `binding` a transition's label names: the binding as it is.
template<formalism::ActionRowViewConcept Binding>
Binding label_row(Binding binding)
{ return binding; }

/// Prepares applying the instantaneous action `record`: nothing (its effects' context the state's, no temporal step).
/// Whether it applies: always.
template<TaskKind Kind, typename Impl, ActionBindingOf<Kind> Binding, formalism::InstantaneousActionRecordView V>
bool prepare_start(Impl& /*impl*/,
                   formalism::Binder<Kind> /*binder*/,
                   formalism::ActionVariantView<Kind> /*action*/,
                   Binding /*binding*/,
                   V /*record*/,
                   const ExtendedStateContext<Kind>& /*state_context*/,
                   ExtendedStateContext<Kind>& /*context*/,
                   TemporalStepper::Kind& /*temporal*/)
{ return true; }

/// Prepares starting the durative action `record` (of `action`, its binding `binding`): whether its duration's bounds
/// admit one and it can end; then its effects' `context` with ?duration the duration its bounds fix, the `temporal`
/// step of its start (the state's open actions name it by its key: a borrowed binding interned), its over-all reads, and
/// its timed effects whose start part holds enabled.
template<TaskKind Kind, typename Impl, ActionBindingOf<Kind> Binding, formalism::DurativeActionRecordView V>
bool prepare_start(Impl& impl,
                   formalism::Binder<Kind> binder,
                   formalism::ActionVariantView<Kind> action,
                   Binding binding,
                   V record,
                   const ExtendedStateContext<Kind>& state_context,
                   ExtendedStateContext<Kind>& context,
                   TemporalStepper::Kind& temporal)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    const auto bounds = duration_bounds(record.start_bounds(), [&](auto bound) { return value_of(bound, state_context, binder); });
    if (!bounds.has_value() || !can_end<Kind>(impl.definition->added, impl.evaluator.transitions.start_added, binder, record, state_context))
        return false;
    if (const auto fixed = point(*bounds); fixed.has_value())
        context = state_context.with_duration(*fixed);
    auto& start = temporal.template emplace<TemporalStepper::Start>(TemporalStepper::Start { .action = Policy::intern(impl, binding), .duration = *bounds });
    add_reads(record.over_all(), binder, impl.evaluator.transitions.happening.over_all);
    enable_timed_effects<Kind>(impl, binder, action, record, state_context, start);
    return true;
}

/// Writes into `out` the successor of applying the instantaneous action of `binding`, or of starting its durative one
/// (none if its duration's bounds admit none or it can never end): its effects apply where their conditions hold (?duration
/// the duration its bounds fix), its timed effects whose start part holds are enabled.
template<TaskKind Kind, typename Impl, ActionBindingOf<Kind> Binding, ScheduleRecording Recording, SuccessorOut<Kind> Out>
void action_transition(Impl& impl,
                       const NodeBuilderView<Kind>& node,
                       const ExtendedStateBuilderView<Kind>& source_state,
                       const StateRepository<Kind>& repository,
                       Binding binding,
                       Recording& recording,
                       Out& out)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    auto& workspace = impl.evaluator.transitions;
    const auto binder = Policy::binder(impl);
    const auto state_context = state_context_of(node, source_state);
    const auto part = bind_action<Kind>(impl, binder, binding);
    const auto action = part.action;

    workspace.happening.clear();
    // What it reads: only the temporal stepper orders a happening by it.
    if (impl.definition->temporal)
        read_action<Kind>(impl, binder, action);

    // Its label: the binding's row (a ground action's own).
    const auto label = [&](auto& transition) { build_action_transition(transition, repository.builders(), label_row(binding)); };
    auto temporal = TemporalStepper::Kind {};
    // Its effects' context: a start's ?duration the duration its bounds fix.
    auto context = state_context;
    const auto applicable =
        std::visit([&](auto record) { return prepare_start<Kind, Impl, Binding>(impl, binder, action, binding, record, state_context, context, temporal); },
                   action.variant());

    if (!applicable)
    {
        start_successor(out, repository, label);
        return;
    }
    auto firing = firing_in<Kind>(impl, binder, context);
    const auto set = Policy::visit_action(impl, action, [&](const auto& owner) { return outcome_set<Kind>(impl, binder, action, owner, firing); });
    workspace.transition_parts.clear();
    workspace.transition_parts.push_back(part);
    apply_transition<Kind>(impl, binder, repository, context, label, set, firing, temporal, recording, out);
}

/// Calls `f(position)` for each timed effect the start of the open action `open` (its row `row`, its durative action
/// `part`) enabled and whose over-all part holds in `state`, the state its end leaves, in the effect's binding; the
/// binder's binding the open action's after.
template<TaskKind Kind, typename Impl, EnvironmentTag E, typename F>
void for_each_enabled_effect(formalism::Binder<Kind> binder,
                             formalism::ActionRowView row,
                             formalism::DurativeActionView<Kind, E> part,
                             const OpenActionChildView& open,
                             const ExtendedStateContext<Kind>& state,
                             F f)
{
    const auto timed_effects = part.timed_effects();
    for (const auto enabled : open.enabled())
    {
        bind_enabled<Kind, Impl>(binder, row, enabled);
        if (holds(binder, timed_effects[enabled.effect().value].over_all_condition(), state))
            f(enabled.effect().value);
    }
    TransitionPolicy<Kind, Impl>::bind(binder, row);
}

/// What ending the open action at position `open` (its row `row`, its durative action `part`) reads: its end's and its over-all
/// condition, its end's effects and choices, and the timed effects its start enabled (their end and over-all parts), each
/// in its binding; the binder's binding the open action's after.
template<TaskKind Kind, typename Impl, EnvironmentTag E>
void read_end(Impl& impl,
              formalism::Binder<Kind> binder,
              formalism::ActionVariantView<Kind> action,
              formalism::ActionRowView row,
              formalism::DurativeActionView<Kind, E> part,
              const OpenActionChildView& open,
              const ExtendedStateContext<Kind>& state)
{
    auto& happening = impl.evaluator.transitions.happening;
    auto& reads = happening.reads;
    const auto end = part.end();
    add_reads(end.condition(), binder, reads);
    // An over-all condition holds on the open interval up to the end: the end reads its FDR variables over all (ordered
    // no earlier than their writers, and their later writers no earlier than it), not at its point.
    add_reads(part.over_all(), binder, happening.over_all);
    read_effects<Kind>(impl, binder, action, TransitionPolicy<Kind, Impl>::end_node(impl, action, part));
    const auto timed_effects = part.timed_effects();
    for_each_enabled_effect<Kind, Impl>(binder,
                                        row,
                                        part,
                                        open,
                                        state,
                                        [&](auto position)
                                        {
                                            const auto timed = timed_effects[position];
                                            add_reads(timed.effect().condition(), binder, reads);
                                            add_reads(timed.over_all_condition(), binder, happening.over_all);
                                        });
    // ponytail: numeric and derived over-all conditions stay point reads at the end (epsilon after their writers and
    // before their later ones); only FDR variables read over all are open at the end.
    reads.terms.insert(happening.over_all.terms.begin(), happening.over_all.terms.end());
    happening.over_all.terms.clear();
    reads.every_variable = reads.every_variable || happening.over_all.every_variable;
    happening.over_all.every_variable = false;
    TransitionPolicy<Kind, Impl>::bind(binder, row);
}

/// end_transition of the open action at position `open` of `state`'s timeline, its durative action `part` (its binding
/// the binder's).
template<TaskKind Kind, typename Impl, EnvironmentTag E, ScheduleRecording Recording, SuccessorOut<Kind> Out>
void end_open_action(Impl& impl,
                     formalism::Binder<Kind> binder,
                     const StateRepository<Kind>& repository,
                     const ExtendedStateContext<Kind>& state,
                     std::uint32_t open,
                     formalism::DurativeActionView<Kind, E> part,
                     Recording& recording,
                     Out& out)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    auto& workspace = impl.evaluator.transitions;
    const auto open_action = state.timeline().open()[open];
    const auto row = urd::resolve(urd::held_key(open_action.action()), *repository.task()->repository());
    const auto label = [&](auto& transition) { build_end_transition(transition, repository.builders(), row, open); };
    const auto end = part.end();
    const auto bounds = duration_bounds(part.end_bounds(), [&](auto bound) { return value_of(bound, state, binder); }, open_action.duration());
    if (!bounds || !holds(binder, end.condition(), state))
    {
        start_successor(out, repository, label);
        return;
    }
    const auto action = Policy::action_of(impl, row);
    const auto objects = keep_objects<Kind>(impl, binder);
    const auto timed_effects = part.timed_effects();
    // Its effects' context: ?duration the duration its start fixed.
    const auto fixed = point(open_action.duration());
    const auto effect_context = fixed.has_value() ? state.with_duration(*fixed) : state;
    // An end effect's bindings: its static extensions whose condition holds; a timed effect's: those its start enabled
    // whose end part holds.
    auto firing = [&](formalism::ActionVariantView<Kind> effect_action, typename EffectNodes<Kind>::Effect node, auto apply)
    {
        const auto effect = effect_of(node);
        const auto context = context_of(effect_context, binder);
        const auto fire = [&]
        {
            if (is_applicable(effect.condition(), context))
                apply();
        };
        const auto timed = std::ranges::find(timed_effects, effect, [](auto each) { return each.effect(); });
        if (timed != timed_effects.end())
            for_each_enabled_effect<Kind, Impl>(binder,
                                                row,
                                                part,
                                                open_action,
                                                state,
                                                [&](auto position)
                                                {
                                                    if (timed_effects.begin() + position == timed)
                                                        fire();
                                                });
        else
            Policy::for_each_static_binding(impl, binder, effect_action, node, fire);
    };

    const auto& end_node = Policy::end_node(impl, action, part);
    workspace.happening.clear();
    read_end<Kind>(impl, binder, action, row, part, open_action, state);
    const auto set = outcome_set<Kind>(impl, binder, action, end_node, firing);
    workspace.transition_parts.clear();
    workspace.transition_parts.push_back(BoundEffects<Kind> { action, node_effects(end_node), objects });
    workspace.transition_parts.push_back(BoundEffects<Kind> { action, timed_effects_of(Policy::durative_node(impl, action, part)), objects });
    const auto temporal = TemporalStepper::Kind(TemporalStepper::End { .open = open, .duration = *bounds });
    apply_transition<Kind>(impl, binder, repository, effect_context, label, set, firing, temporal, recording, out);
}

/// Writes into `out` the successor of ending the open durative action at position `open` (none if its duration's bounds
/// at its end admit none or its end's condition does not hold): its end's effects and choices apply for the bindings of
/// their variables whose conditions hold, and the timed effects its start enabled for those whose end part holds; it
/// reads its over-all condition up to here. ?duration is the duration its start fixed.
template<TaskKind Kind, typename Impl, ScheduleRecording Recording, SuccessorOut<Kind> Out>
void end_transition(Impl& impl,
                    const NodeBuilderView<Kind>& node,
                    const ExtendedStateBuilderView<Kind>& source_state,
                    const StateRepository<Kind>& repository,
                    std::uint32_t open,
                    Recording& recording,
                    Out& out)
{
    const auto binder = TransitionPolicy<Kind, Impl>::binder(impl);
    const auto state_context = state_context_of(node, source_state);
    with_open<Kind>(impl,
                    binder,
                    *node.context().task()->repository(),
                    urd::held_key(state_context.timeline().open()[open].action()),
                    [&](auto part) { end_open_action<Kind>(impl, binder, repository, state_context, open, part, recording, out); });
}

/// Writes into `out` the successor of the task's initial outcomes from `node`, the initial node (PPDDL's probabilistic
/// initial effects; the environment's successor checks that it is): each effect picks one of its
/// outcomes by its probability, independently of the others (a mixture per effect, their product), and each joint pick is
/// an outcome whose state is the node's with the picked outcomes' deletes, then their adds (an add wins, as in PDDL), then
/// their values; nothing else changes, its accumulators the node's. A task without probabilistic initial effects has one
/// outcome, the node's state. Its label is the initial transition.
template<TaskKind Kind, SuccessorOut<Kind> Out>
void initial_transition(const NodeBuilderView<Kind>& node, const StateRepository<Kind>& repository, Out& out)
{
    const auto& task = *node.context().task();
    auto& fdr = *task.fdr_context();
    const auto source_state = node.state().unpack();
    const auto accumulators = node.accumulators();
    const auto label = [&](auto& transition) { build_initial_transition(transition, repository.builders()); };

    // The outcomes of each probabilistic initial effect, by effect.
    auto choices = urd::Sequence<urd::Sequence<formalism::InitialOutcomeView>>();
    for (const auto outcome : task.task().initial_outcomes())
    {
        if (choices.size() <= outcome.choice())
            choices.resize(outcome.choice() + 1);
        choices[outcome.choice()].push_back(outcome);
    }
    // ponytail: the distributions built per call (a task has one initial distribution: no workspace kept for it).
    auto distributions = OutcomeDistributions<formalism::InitialOutcomeView> {};
    auto probabilities = urd::Sequence<ygg::float_t>();
    auto set = distributions.unit();
    for (const auto& outcomes : choices)
    {
        const auto base = distributions.begin_operands();
        probabilities.clear();
        for (const auto outcome : outcomes)
        {
            distributions.push_operand(distributions.single(outcome));
            probabilities.push_back(outcome.probability());
        }
        set = distributions.product(set, distributions.mixture_of_operands(base, probabilities));
    }

    write_successor(
        out,
        repository,
        label,
        distributions,
        set,
        [](auto /*picks*/) { return true; },
        [&](auto picks, auto& outcome)
        {
            return build_outcome(repository,
                                 outcome,
                                 [&](UnextendedStateBuilder<Kind>& state)
                                 {
                                     state.assign_contents(source_state);
                                     for (const auto polarity : { false, true })
                                         for (const auto picked : picks)
                                             for (const auto literal : picked.literals())
                                             {
                                                 if (literal.polarity() != polarity)
                                                     continue;
                                                 const auto fact = fdr.fact(literal.atom());
                                                 if (polarity)
                                                     state.set(fact);
                                                 else if (source_state.value(fact.variable()) == fact.value())
                                                     state.set(fact.variable(), formalism::FDRValue::none());
                                             }
                                     for (const auto picked : picks)
                                         for (const auto value : picked.fterm_values())
                                             state.set(value.fterm().index(), value.value());
                                     return Applied { accumulators, true };
                                 });
        });
}

}  // namespace tyr::planning

#endif
