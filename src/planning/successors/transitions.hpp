// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_TRANSITIONS_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_TRANSITIONS_HPP_

#include "../added_facts.hpp"
#include "outcome_builder.hpp"
#include "outcome_distributions.hpp"
#include "temporal_transitions.hpp"
#include "transition_workspace.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/effect_binder.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/initial_outcome_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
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
#include <stdexcept>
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
///   binding(impl, binder)                     the binding the binder holds (empty for ground)
///   action_of(impl, binding)                  an action binding's action (an open action's row too)
///   bind(binder, row)                         puts an action binding into the binder's binding
///   for_each_static_binding(impl, binder, a, e, f)
///                                             f() for each binding of e's variables its static condition allows
///   for_each_firing_binding(impl, binder, a, e, context, apply)
///                                             the bindings in which an effect of an applied or started action fires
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
                  [&](urd::data<formalism::FDRFact<formalism::FluentTag>> fact, bool /*positive*/) { reads.variables.push_back(fact.variable); });
    if (!condition.template literals<formalism::DerivedTag>().empty())
        reads.every_variable = true;
    for (const auto constraint : condition.numeric_constraints())
    {
        add_fluent_terms(ground(constraint.left_operand(), binder), reads);
        add_fluent_terms(ground(constraint.right_operand(), binder), reads);
    }
}

/// A duration bound's number in `state`, in the binder's binding.
template<TaskKind Kind, TaskKind StateKind>
ygg::float_t value_of(formalism::FunctionExpressionView<Kind> expression, const StateContext<StateKind>& state, formalism::Binder<Kind> binder)
{ return evaluate(expression, context_of(state, binder)); }

/// Whether `condition` holds in `state`, in the binder's binding.
template<TaskKind Kind, TaskKind StateKind>
bool holds(formalism::Binder<Kind> binder, formalism::ConjunctiveConditionView<Kind> condition, const StateContext<StateKind>& state)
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

/// The reads of `effects` of `action`: their conditions, for each binding of their variables (evaluated, whether they
/// fire or not).
template<TaskKind Kind, typename Impl>
void read_effects(Impl& impl, formalism::Binder<Kind> binder, formalism::ActionVariantView<Kind> action, formalism::ConditionalEffectListView<Kind> effects)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    auto& reads = impl.evaluator.transitions.happening.reads;
    for (const auto effect : effects)
        Policy::for_each_static_binding(impl, binder, action, effect, [&] { add_reads(effect.condition(), binder, reads); });
}

/// The reads of `choices` of `action` (of environment E, named: a choice list does not name it): their outcomes' effects'
/// conditions (which include the choices'), nested ones too.
template<TaskKind Kind, NatureEnvironment E, typename Impl>
void read_choices(Impl& impl, formalism::Binder<Kind> binder, formalism::ActionVariantView<Kind> action, formalism::ChoiceListView<Kind, E> choices)
{
    for (const auto element : choices)
        urd::visit_view(element,
                        [&](auto choice)
                        {
                            for (const auto outcome : choice.outcomes())
                            {
                                read_effects<Kind>(impl, binder, action, outcome.effects());
                                read_choices<Kind, E>(impl, binder, action, outcome.choices());
                            }
                        });
}

/// The reads of the choices of `owner` (an action, or a durative action's start or end).
template<TaskKind Kind, typename Impl, NatureEnvironment E>
void read_owner_choices(Impl& impl, formalism::Binder<Kind> binder, formalism::ActionVariantView<Kind> action, formalism::ActionView<Kind, E> owner)
{ read_choices<Kind, E>(impl, binder, action, owner.choices()); }

/// A deterministic owner has no choices.
template<TaskKind Kind, typename Impl>
void read_owner_choices(Impl& /*impl*/,
                        formalism::Binder<Kind> /*binder*/,
                        formalism::ActionVariantView<Kind> /*action*/,
                        formalism::ActionView<Kind, DeterministicTag> /*owner*/)
{
}

/// What applying (or starting) `action` reads in the binder's binding: its condition, and its effects' and choices'
/// conditions in each binding of their variables (a start's over-all condition and timed effects: start_transition).
template<TaskKind Kind, typename Impl>
void read_action(Impl& impl, formalism::Binder<Kind> binder, formalism::ActionVariantView<Kind> action)
{
    add_reads(formalism::condition_of(action), binder, impl.evaluator.transitions.happening.reads);
    read_effects<Kind>(impl, binder, action, formalism::effects_of(action));
    std::visit([&](auto record) { read_owner_choices<Kind>(impl, binder, action, formalism::instantaneous_of(record)); }, action.variant());
}

/// Throws std::invalid_argument where `node`'s state belongs to another task than `task`.
template<TaskKind Kind>
void validate_task(const TaskPtr<Kind>& task, const NodeBuilderView<Kind>& node)
{
    if (node.context().task() != task)
        throw std::invalid_argument("SuccessorGenerator: state belongs to a different task.");
}

/**
 * Ending
 */

/// Whether a positive fluent fact of a condition holds in a state (positive_facts).
template<TaskKind StateKind>
bool holds_now(formalism::FDRFactView<formalism::FluentTag> fact, const StateContext<StateKind>& context)
{ return is_applicable<formalism::PositiveTag>(fact, context); }

inline bool holds_now(formalism::LiteralView<LiftedTag, formalism::FluentTag> literal, const ApplicabilityContext& context)
{ return is_applicable(literal, context); }

/// Whether a durative action started now (in the binder's binding) can end, as far as the task tells without a search:
/// each static literal of its over-all and end conditions holds, and each positive fluent fact of them holds now or may be
/// added (`added`).
/// ponytail: in a lifted task a predicate's adders stand in for the ground task's relaxed reachability of each atom, and
/// grounding's reachability is from the initial state (a timed initial literal deleting an atom for good comes later).
template<TaskKind Kind, typename Part>
bool can_end(const AddedFacts<Kind>& added, formalism::Binder<Kind> binder, Part part, const StateContext<Kind>& state)
{
    const auto& context = context_of(state, binder);
    const auto may_hold = [&](formalism::ConjunctiveConditionView<Kind> condition)
    {
        return is_applicable(condition.template literals<formalism::StaticTag>(), context)
               && std::ranges::all_of(positive_facts(condition), [&](const auto fact) { return added.may_be_added(fact) || holds_now(fact, context); });
    };
    return may_hold(part.over_all()) && may_hold(part.end().condition());
}

/**
 * Open actions
 */

/// Calls `f(durative action)` with the durative action of the open action `open` (its binding a row of the task's
/// `repository`), its binding the binder's.
template<TaskKind Kind, typename Impl, typename F>
auto with_open(Impl& impl, formalism::Binder<Kind> binder, const formalism::Repository& repository, const OpenAction& open, F&& f)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    const auto row = urd::resolve(open.action, repository);
    Policy::bind(binder, row);
    return with_running_durative_action(Policy::action_of(impl, row), std::forward<F>(f));
}

/// Puts the binding of the timed effect `enabled` (its open action's `row`, extended by the objects its start recorded)
/// into the binder's binding.
template<TaskKind Kind, typename Impl>
void bind_enabled(Impl& impl, formalism::Binder<Kind> binder, formalism::ActionRowView row, const TimelineBuilder& parts, const EnabledEffect& enabled)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    Policy::bind(binder, row);
    for (const auto& object : objects_of(parts, enabled))
        Policy::binding(impl, binder).push_back(std::get<urd::index<formalism::Object>>(object));
}

/// Whether every open durative action's over-all condition holds in `state` (an outcome's, closed under the axioms).
template<TaskKind Kind, typename Impl>
bool over_all_conditions_hold(Impl& impl, const StateBuilderView<Kind>& state)
{
    const auto binder = TransitionPolicy<Kind, Impl>::binder(impl);
    const auto context = StateContext<Kind>(*state.context().task(), state);
    for (const auto& open : urd::record(context.timeline()).open)
        if (!with_open<Kind>(impl, binder, *state.context().task()->repository(), open, [&](auto part) { return holds(binder, part.over_all(), context); }))
            return false;
    return true;
}

/// Whether an end writing `writes` falsifies an over-all condition with the facts `positives` and `negatives`: it adds a
/// fact the condition needs another value of, or one it excludes, or deletes one it needs.
inline bool contradicts(const FiredEffects& writes, const FactList& positives, const FactList& negatives)
{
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
/// binding of their variables its static condition allows) into `writes`, its over-all condition's facts into `positives`
/// and `negatives`.
template<TaskKind Kind, typename Impl>
void collect_end_facts(Impl& impl,
                       formalism::Binder<Kind> binder,
                       const formalism::Repository& repository,
                       const StateContext<Kind>& state,
                       const OpenAction& open,
                       FiredEffects& writes,
                       FactList& positives,
                       FactList& negatives)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    writes.clear();
    positives.clear();
    negatives.clear();
    const auto action = Policy::action_of(impl, urd::resolve(open.action, repository));
    with_open<Kind>(impl,
                    binder,
                    repository,
                    open,
                    [&](auto part)
                    {
                        for_each_fact(part.over_all(),
                                      binder,
                                      [&](urd::data<formalism::FDRFact<formalism::FluentTag>> fact, bool positive)
                                      { (positive ? positives : negatives).push_back(fact); });
                        for (const auto effect : part.end().effects())
                            if (reads_no_state(effect.condition()))
                                Policy::for_each_static_binding(impl,
                                                                binder,
                                                                action,
                                                                effect,
                                                                [&]
                                                                {
                                                                    if (!holds(binder, effect.condition(), state))
                                                                        return;
                                                                    for_each_fact(effect,
                                                                                  binder,
                                                                                  [&](urd::data<formalism::FDRFact<formalism::FluentTag>> fact, bool adds)
                                                                                  { adds ? writes.add_add(fact) : writes.add_delete(fact); });
                                                                });
                    });
}

/// Whether the open durative actions of `state` can all still end, as far as pairs of them tell: an open action whose end
/// falsifies another's over-all condition must end after it, so two of them that do so to each other never both end, and
/// one must end no earlier than the earliest end of the other its start allows (start_p - start_e <= max_e - min_p).
template<TaskKind Kind, typename Impl>
bool open_actions_can_end(Impl& impl, const StateBuilderView<Kind>& state)
{
    const auto binder = TransitionPolicy<Kind, Impl>::binder(impl);
    const auto context = StateContext<Kind>(*state.context().task(), state);
    const auto& open = urd::record(context.timeline()).open;
    const auto& repository = *state.context().task()->repository();
    auto& workspace = impl.evaluator.transitions;
    const auto must_end_after = [&](const OpenAction& ender, const OpenAction& protector)
    {
        // The network bounds start_p - start_e from below by -distance(p, e).
        const auto back = context.timeline().network().distance(protector.start, ender.start);
        if (back.value == formalism::infinity || ender.max_duration.value == formalism::infinity)
            return true;
        const auto slack = ygg::FloatTolerance<ygg::float_t>::tolerance(ender.max_duration.value, 0);
        return -back.value <= ender.max_duration.value - protector.min_duration.value + slack;
    };
    // Each open action's end writes and over-all facts, collected once for this state.
    auto& writes = workspace.end_writes;
    auto& positives = workspace.over_all_positives;
    auto& negatives = workspace.over_all_negatives;
    writes.resize(open.size());
    positives.resize(open.size());
    negatives.resize(open.size());
    for (std::size_t i = 0; i < open.size(); ++i)
        collect_end_facts<Kind>(impl, binder, repository, context, open[i], writes[i], positives[i], negatives[i]);
    for (std::size_t i = 0; i < open.size(); ++i)
        for (std::size_t j = i + 1; j < open.size(); ++j)
        {
            const auto i_blocked = contradicts(writes[i], positives[j], negatives[j]);
            const auto j_blocked = contradicts(writes[j], positives[i], negatives[i]);
            if (i_blocked && j_blocked)
                return false;
            if ((i_blocked && !must_end_after(open[i], open[j])) || (j_blocked && !must_end_after(open[j], open[i])))
                return false;
        }
    return true;
}

/// Disables the timed effects of the successor `state` (whose temporal part is `parts`) whose over-all part fails in it
/// (the stepper's monitor), in the monitor's own binding. Whether the open actions' over-all conditions hold is the axiom
/// step's to say (applicable).
template<TaskKind Kind, typename Impl>
void monitor_open_actions(Impl& impl, const StateRepository<Kind>& repository, const StateBuilder<Kind>& state, TimelineBuilder& parts)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    const auto binder = Policy::monitor_binder(impl);
    const auto context = StateContext<Kind>(repository, state);
    for (std::uint32_t position = 0; position < parts.open.size(); ++position)
    {
        if (enabled_of(parts, position).empty())
            continue;
        const auto row = urd::resolve(parts.open[position].action, *repository.task()->repository());
        with_running_durative_action(Policy::action_of(impl, row),
                                     [&](auto part)
                                     {
                                         const auto timed_effects = part.timed_effects();
                                         disable_if(parts,
                                                    position,
                                                    [&](const EnabledEffect& enabled)
                                                    {
                                                        bind_enabled<Kind>(impl, binder, row, parts, enabled);
                                                        return !holds(binder, timed_effects[enabled.effect.value].over_all_condition(), context);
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
    for (const auto object : TransitionPolicy<Kind, Impl>::binding(impl, binder))
        objects.push_back(object);
    return std::span<const urd::index<formalism::Object>>(objects);
}

/// Binds the action binding `binding` in the binder's binding: its action's effects, in the objects they apply in.
template<TaskKind Kind, typename Impl, ActionBindingOf<Kind> Binding>
formalism::BoundEffects<Kind> bind_action(Impl& impl, formalism::Binder<Kind> binder, Binding binding)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    Policy::bind(binder, binding);
    const auto action = Policy::action_of(impl, binding);
    return formalism::BoundEffects<Kind> { action, formalism::effects_of(action), keep_objects<Kind>(impl, binder) };
}

/// The bindings in which an effect of an applied or started action fires in `context` (the policy's).
template<TaskKind Kind, typename Impl>
auto firing_in(Impl& impl, formalism::Binder<Kind> binder, const StateContext<Kind>& context)
{
    return [&impl, binder, &context](formalism::ActionVariantView<Kind> action, formalism::ConditionalEffectView<Kind> effect, auto apply)
    { TransitionPolicy<Kind, Impl>::for_each_firing_binding(impl, binder, action, effect, context, apply); };
}

/// The distributions of the choices of `owner` (an action, or a durative action's start or end) whose instances fire, as
/// `firing` gives an effect's bindings.
template<TaskKind Kind, typename Impl, NatureEnvironment E>
OutcomeRange outcome_set(Impl& impl,
                         formalism::Binder<Kind> binder,
                         formalism::ActionVariantView<Kind> action,
                         formalism::ActionView<Kind, E> owner,
                         formalism::ForEachFiringBinding<Kind> firing)
{
    auto& workspace = impl.evaluator.transitions;
    workspace.outcome_distributions.clear();
    workspace.outcome_builder.clear();
    auto own = [&](formalism::ConditionalEffectView<Kind> effect, auto apply) { firing(action, effect, apply); };
    return workspace.outcome_builder.build(workspace.outcome_distributions, action, owner.choices(), TransitionPolicy<Kind, Impl>::binding(impl, binder), own);
}

/// A deterministic owner has no choices: one outcome.
template<TaskKind Kind, typename Impl>
OutcomeRange outcome_set(Impl& impl,
                         formalism::Binder<Kind> /*binder*/,
                         formalism::ActionVariantView<Kind> /*action*/,
                         formalism::ActionView<Kind, DeterministicTag> /*owner*/,
                         formalism::ForEachFiringBinding<Kind> /*firing*/)
{
    auto& workspace = impl.evaluator.transitions;
    workspace.outcome_distributions.clear();
    workspace.outcome_builder.clear();
    return workspace.outcome_distributions.unit();
}

/// Whether `binding` applies in `node`'s state: its action's condition holds, and the effects that fire in it neither
/// conflict nor are undefined (FiredEffects: collect).
template<TaskKind Kind, typename Impl, ActionBindingOf<Kind> Binding>
bool binding_applies(Impl& impl, const NodeBuilderView<Kind>& node, Binding binding)
{
    auto& workspace = impl.evaluator.transitions;
    const auto binder = TransitionPolicy<Kind, Impl>::binder(impl);
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    const auto part = bind_action<Kind>(impl, binder, binding);
    if (!holds(binder, formalism::condition_of(part.action), state_context))
        return false;
    auto firing = firing_in<Kind>(impl, binder, state_context);
    return collect(std::span<const formalism::BoundEffects<Kind>>(&part, 1),
                   std::span<const formalism::BoundPick<Kind>> {},
                   state_context,
                   binder,
                   formalism::ForEachFiringBinding<Kind>(firing),
                   workspace.happening.effects,
                   workspace.families);
}

/// Writes into `out` the successor of `node` by the happening labeled `label`: each joint outcome of `set` applies the
/// workspace's transition parts and its picks for the bindings `firing` gives, then (in a temporal task) adds the
/// happening to the temporal parts (its reads given, its writes the effects fired); failed where the temporal network
/// becomes inconsistent.
template<TaskKind Kind, typename Impl, typename Label, ScheduleRecording Recording, SuccessorOut<Kind> Out>
void apply_transition(Impl& impl,
                      formalism::Binder<Kind> binder,
                      const StateRepository<Kind>& repository,
                      const StateContext<Kind>& context,
                      const Label& label,
                      OutcomeRange set,
                      formalism::ForEachFiringBinding<Kind> firing,
                      const TemporalStepper::Kind& temporal,
                      Recording& recording,
                      Out& out)
{
    auto& workspace = impl.evaluator.transitions;
    const auto effects = std::span<const formalism::BoundEffects<Kind>>(workspace.transition_parts);
    // The picks with their choice bindings.
    const auto bound = [&](auto picks)
    {
        workspace.outcome_picks.clear();
        for (const auto& pick : picks)
            workspace.outcome_picks.push_back(formalism::BoundPick<Kind> { pick.action, pick.effects, workspace.outcome_builder.binding(pick.binding) });
        return std::span<const formalism::BoundPick<Kind>>(workspace.outcome_picks);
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
                                 [&](StateBuilder<Kind>& state)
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
                                             context.task().task().timed_literals().size(),
                                             workspace.happening,
                                             temporal,
                                             accumulators,
                                             [&](TimelineBuilder& parts) { return monitor_open_actions<Kind>(impl, repository, state, parts); },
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
                          const StateContext<Kind>& state,
                          TemporalStepper::Start& start)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    auto& workspace = impl.evaluator.transitions;
    auto& happening = workspace.happening;
    workspace.start_enabled.clear();
    workspace.start_enabled_objects.clear();
    const auto timed_effects = part.timed_effects();
    for (std::size_t i = 0; i < timed_effects.size(); ++i)
        Policy::for_each_static_binding(impl,
                                        binder,
                                        action,
                                        timed_effects[i].effect(),
                                        [&]
                                        {
                                            const auto timed = timed_effects[i];
                                            add_reads(timed.start_condition(), binder, happening.reads);
                                            add_reads(timed.over_all_condition(), binder, happening.over_all);
                                            if (!holds(binder, timed.start_condition(), state))
                                                return;
                                            const auto& extended = Policy::binding(impl, binder);
                                            const auto first = static_cast<std::uint32_t>(workspace.start_enabled_objects.size());
                                            for (auto k = binding_arity(action); k < extended.size(); ++k)
                                                workspace.start_enabled_objects.push_back(extended[k]);
                                            workspace.start_enabled.push_back(
                                                EnabledEffect { Timepoint(0),
                                                                TimedEffectPosition(static_cast<TimedEffectPosition::value_type>(i)),
                                                                first,
                                                                static_cast<std::uint32_t>(workspace.start_enabled_objects.size()) - first });
                                        });
    start.enabled = std::span<const EnabledEffect>(workspace.start_enabled);
    start.enabled_objects = std::span<const urd::index<formalism::Object>>(workspace.start_enabled_objects);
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
                   const StateContext<Kind>& /*state_context*/,
                   StateContext<Kind>& /*context*/,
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
                   const StateContext<Kind>& state_context,
                   StateContext<Kind>& context,
                   TemporalStepper::Kind& temporal)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    const auto bounds = duration_bounds(record.start_bounds(), [&](auto bound) { return value_of(bound, state_context, binder); });
    if (!bounds.has_value() || !can_end<Kind>(impl.definition->added, binder, record, state_context))
        return false;
    if (const auto fixed = formalism::Bound::point(bounds->first, bounds->second); fixed.has_value())
        context = state_context.with_duration(*fixed);
    auto& start = temporal.template emplace<TemporalStepper::Start>(
        TemporalStepper::Start { .action = Policy::intern(impl, binding), .min_duration = bounds->first, .max_duration = bounds->second });
    add_reads(record.over_all(), binder, impl.evaluator.transitions.happening.over_all);
    enable_timed_effects<Kind>(impl, binder, action, record, state_context, start);
    return true;
}

/// Writes into `out` the successor of applying the instantaneous action of `binding`, or of starting its durative one
/// (none if its duration's bounds admit none or it can never end): its effects apply where their conditions hold (?duration
/// the duration its bounds fix), its timed effects whose start part holds are enabled.
template<TaskKind Kind, typename Impl, ActionBindingOf<Kind> Binding, ScheduleRecording Recording, SuccessorOut<Kind> Out>
void action_transition(Impl& impl, const NodeBuilderView<Kind>& node, const StateRepository<Kind>& repository, Binding binding, Recording& recording, Out& out)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    auto& workspace = impl.evaluator.transitions;
    const auto binder = Policy::binder(impl);
    const auto source_state = node.state().unpack();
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
    const auto set =
        std::visit([&](auto record) { return outcome_set<Kind>(impl, binder, action, formalism::instantaneous_of(record), firing); }, action.variant());
    workspace.transition_parts.clear();
    workspace.transition_parts.push_back(part);
    apply_transition<Kind>(impl, binder, repository, context, label, set, firing, temporal, recording, out);
}

/// Calls `f` in each binding its start enabled the timed effect at `effect` of the open action at position `open` (its
/// row `row`) in; the binder's binding the open action's after.
template<TaskKind Kind, typename Impl, typename F>
void for_each_enabled_binding(Impl& impl,
                              formalism::Binder<Kind> binder,
                              formalism::ActionRowView row,
                              const TimelineBuilder& parts,
                              std::uint32_t open,
                              std::uint32_t effect,
                              F f)
{
    for (const auto& enabled : enabled_of(parts, open))
        if (enabled.effect.value == effect)
        {
            bind_enabled<Kind>(impl, binder, row, parts, enabled);
            f();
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
              const TimelineBuilder& parts,
              std::uint32_t open)
{
    auto& happening = impl.evaluator.transitions.happening;
    auto& reads = happening.reads;
    const auto end = part.end();
    add_reads(end.condition(), binder, reads);
    // An over-all condition holds on the open interval up to the end: the end reads its FDR variables over all (ordered
    // no earlier than their writers, and their later writers no earlier than it), not at its point.
    add_reads(part.over_all(), binder, happening.over_all);
    read_effects<Kind>(impl, binder, action, end.effects());
    read_owner_choices<Kind>(impl, binder, action, end);
    const auto timed_effects = part.timed_effects();
    for (const auto& enabled : enabled_of(parts, open))
    {
        bind_enabled<Kind>(impl, binder, row, parts, enabled);
        const auto timed = timed_effects[enabled.effect.value];
        add_reads(timed.effect().condition(), binder, reads);
        add_reads(timed.over_all_condition(), binder, happening.over_all);
    }
    // ponytail: numeric and derived over-all conditions stay point reads at the end (epsilon after their writers and
    // before their later ones); only FDR variables read over all are open at the end.
    for (const auto term : happening.over_all.terms)
        reads.terms.push_back(term);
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
                     const StateContext<Kind>& state,
                     std::uint32_t open,
                     formalism::DurativeActionView<Kind, E> part,
                     Recording& recording,
                     Out& out)
{
    using Policy = TransitionPolicy<Kind, Impl>;
    auto& workspace = impl.evaluator.transitions;
    const auto& parts = urd::record(state.timeline());
    const auto& open_action = parts.open[open];
    const auto row = urd::resolve(open_action.action, *repository.task()->repository());
    const auto label = [&](auto& transition) { build_end_transition(transition, repository.builders(), row, open); };
    const auto end = part.end();
    const auto bounds =
        duration_bounds(part.end_bounds(), [&](auto bound) { return value_of(bound, state, binder); }, open_action.min_duration, open_action.max_duration);
    if (!bounds || !holds(binder, end.condition(), state))
    {
        start_successor(out, repository, label);
        return;
    }
    const auto action = Policy::action_of(impl, row);
    const auto objects = keep_objects<Kind>(impl, binder);
    const auto timed_effects = part.timed_effects();
    // Its effects' context: ?duration the duration its start fixed.
    const auto fixed = formalism::Bound::point(open_action.min_duration, open_action.max_duration);
    const auto effect_context = fixed.has_value() ? state.with_duration(*fixed) : state;
    // An end effect's bindings: its static extensions whose condition holds; a timed effect's: those its start enabled
    // whose end part holds.
    auto firing = [&](formalism::ActionVariantView<Kind> effect_action, formalism::ConditionalEffectView<Kind> effect, auto apply)
    {
        const auto context = context_of(effect_context, binder);
        const auto fire = [&]
        {
            if (is_applicable(effect.condition(), context))
                apply();
        };
        const auto timed = std::ranges::find(timed_effects, effect, [](auto each) { return each.effect(); });
        if (timed != timed_effects.end())
            for_each_enabled_binding<Kind>(impl, binder, row, parts, open, static_cast<std::uint32_t>(timed - timed_effects.begin()), fire);
        else
            Policy::for_each_static_binding(impl, binder, effect_action, effect, fire);
    };

    workspace.happening.clear();
    read_end<Kind>(impl, binder, action, row, part, parts, open);
    const auto set = outcome_set<Kind>(impl, binder, action, end, firing);
    workspace.transition_parts.clear();
    workspace.transition_parts.push_back(formalism::BoundEffects<Kind> { action, end.effects(), objects });
    workspace.transition_parts.push_back(formalism::BoundEffects<Kind> { action, timed_effects, objects });
    const auto temporal = TemporalStepper::Kind(TemporalStepper::End { .open = open, .min_duration = bounds->first, .max_duration = bounds->second });
    apply_transition<Kind>(impl, binder, repository, effect_context, label, set, firing, temporal, recording, out);
}

/// Writes into `out` the successor of ending the open durative action at position `open` (none if its duration's bounds
/// at its end admit none or its end's condition does not hold): its end's effects and choices apply for the bindings of
/// their variables whose conditions hold, and the timed effects its start enabled for those whose end part holds; it
/// reads its over-all condition up to here. ?duration is the duration its start fixed.
template<TaskKind Kind, typename Impl, ScheduleRecording Recording, SuccessorOut<Kind> Out>
void end_transition(Impl& impl, const NodeBuilderView<Kind>& node, const StateRepository<Kind>& repository, std::uint32_t open, Recording& recording, Out& out)
{
    const auto binder = TransitionPolicy<Kind, Impl>::binder(impl);
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    with_open<Kind>(impl,
                    binder,
                    *node.context().task()->repository(),
                    urd::record(state_context.timeline()).open[open],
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
    auto choices = urd::Store<urd::sequence<urd::Store<urd::sequence<formalism::InitialOutcomeView>>>>();
    for (const auto outcome : task.task().initial_outcomes())
    {
        if (choices.size() <= outcome.choice())
            choices.resize(outcome.choice() + 1);
        choices[outcome.choice()].push_back(outcome);
    }
    // ponytail: the distributions built per call (a task has one initial distribution: no workspace kept for it).
    auto distributions = OutcomeDistributions<formalism::InitialOutcomeView> {};
    auto probabilities = urd::Store<urd::sequence<ygg::float_t>>();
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
            return build_outcome(
                repository,
                outcome,
                [&](StateBuilder<Kind>& state)
                {
                    state.assign_unextended_part(source_state);
                    state.clear_extended_part();
                    for (const auto polarity : { false, true })
                        for (const auto picked : picks)
                            for (const auto literal : picked.literals())
                            {
                                if (literal.polarity() != polarity)
                                    continue;
                                const auto fact = fdr.fact(literal.atom());
                                if (polarity)
                                    state.set(fact);
                                else if (source_state.fact_storage().get(fact.variable().index()) == fact.value())
                                    state.set(urd::data<formalism::FDRFact<formalism::FluentTag>> { fact.variable().index(), formalism::FDRValue::none() });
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
