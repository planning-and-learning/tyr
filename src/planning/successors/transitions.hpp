// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_TRANSITIONS_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_TRANSITIONS_HPP_

#include "outcome_builder.hpp"
#include "outcome_distributions.hpp"
#include "temporal_transitions.hpp"
#include "transition_workspace.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/initial_outcome_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/applicability_lifted.hpp"
#include "tyr/planning/successors/effect_binder.hpp"
#include "tyr/planning/successors/firing.hpp"
#include "tyr/planning/successors/successor_generator.hpp"

#include <algorithm>
#include <boost/compat/function_ref.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace tyr::planning
{

/// The transitions of a successor generator, ground or lifted, written once: a ground action is a lifted one whose
/// binding is empty (GroundBinder), so a transition takes the same steps over the same data either way. They work on the
/// generator's Impl (its definition, its TransitionWorkspace `evaluator.transitions`) and a binder (which binding they bind effects in: a transition's, or the
/// monitor's). What only one kind has is its TransitionPolicy, static functions as RPGPolicy's:
///
///   Kind, Binder, Impl                        the task kind; what binds its effects; the generator's Impl
///   binder(impl), monitor_binder(impl)        a transition's binder, and the one the monitor uses (its own binding)
///   binding(impl, binder)                     the binding the binder holds (empty for ground)
///   action_of(impl, binding)                  an action binding's action (an open action's row too)
///   bind(binder, row)                         puts an action binding into the binder's binding
///   for_each_static_binding(impl, binder, a, e, f)
///                                             f() for each binding of e's variables its static condition allows
///   for_each_firing_binding(impl, binder, a, e, context, apply)
///                                             the bindings in which an effect of an applied or started action fires
///   label_binding(binding), intern(impl, b)   its label's binding (none where borrowed), and an interned one (a start)
///   can_end(impl, binder, part, context)      whether a durative action started now can end
///   finish(impl, out, node, binding, label)   what an action transition does after it wrote its successor
template<TaskKind Kind, typename Impl>
struct TransitionPolicy;

/**
 * Reading and evaluating in a binding
 */

/// Adds what a condition reads in the binder's binding to `reads` (add_reads of its ground condition).
inline void add_reads(formalism::ConjunctiveConditionView<GroundTag> condition, GroundBinder /*binder*/, Reads& reads) { add_reads(condition, reads); }

inline void add_reads(formalism::ConjunctiveConditionView<LiftedTag> condition, LiftedBinder binder, Reads& reads)
{
    auto& grounder = *binder.grounder;
    for (const auto literal : condition.template literals<formalism::FluentTag>())
        reads.variables.push_back(binder.fdr->fact(formalism::ground(literal.atom(), grounder).first).variable().index());
    if (!condition.template literals<formalism::DerivedTag>().empty())
        reads.every_variable = true;
    for (const auto constraint : condition.numeric_constraints())
    {
        add_fluent_terms(formalism::ground(constraint.left_operand(), grounder), reads);
        add_fluent_terms(formalism::ground(constraint.right_operand(), grounder), reads);
    }
}

/// A function expression's number (a duration bound's) in `state`, in the binder's binding.
template<typename Binder, typename Expression, TaskKind StateKind>
ygg::float_t value_of(Expression expression, const StateContext<StateKind>& state, Binder binder)
{ return evaluate(expression, context_of(state, binder)); }

/// Whether `condition` holds in `state`, in the binder's binding.
template<typename Binder, typename Condition, TaskKind StateKind>
bool holds(Binder binder, Condition condition, const StateContext<StateKind>& state)
{ return is_applicable(condition, context_of(state, binder)); }

/// Whether `binding` (what a transition binds: TransitionPolicy) applies in `node`'s state: its action's condition holds,
/// and the effects that fire in it neither conflict nor are undefined (FiredEffects: collect).
template<typename Policy, typename Binding>
bool binding_applies(typename Policy::Impl& impl,
                     TransitionWorkspace<typename Policy::Kind>& workspace,
                     const NodeBuilderView<typename Policy::Kind>& node,
                     Binding binding);

/// The reads of `effects` of `action`: their conditions, for each binding of their variables (evaluated, whether they
/// fire or not).
template<typename Policy, typename Effects>
void read_effects(typename Policy::Impl& impl,
                  typename Policy::Binder binder,
                  formalism::ActionVariantView<typename Policy::Kind> action,
                  Effects effects,
                  Happening& happening)
{
    for (const auto effect : effects)
        Policy::for_each_static_binding(impl, binder, action, effect, [&] { add_reads(effect.condition(), binder, happening.reads); });
}

/// The reads of `choices` of `action`: their outcomes' effects' conditions (which include the choices'), nested ones too.
template<typename Policy, typename Choices>
void read_choices(typename Policy::Impl& impl,
                  typename Policy::Binder binder,
                  formalism::ActionVariantView<typename Policy::Kind> action,
                  Choices choices,
                  Happening& happening)
{
    for (const auto element : choices)
        urd::visit_view(element,
                        [&](auto choice)
                        {
                            for (const auto outcome : choice.outcomes())
                            {
                                read_effects<Policy>(impl, binder, action, outcome.effects(), happening);
                                read_choices<Policy>(impl, binder, action, outcome.choices(), happening);
                            }
                        });
}

/// The reads of the choices of `owner` (an action, or a durative action's end), where its environment has them.
template<typename Policy, typename Owner>
void read_owner_choices(typename Policy::Impl& impl,
                        typename Policy::Binder binder,
                        formalism::ActionVariantView<typename Policy::Kind> action,
                        Owner owner,
                        Happening& happening)
{
    if constexpr (formalism::has_nature_choices<typename urd::view_kind<Owner>::type>)
        read_choices<Policy>(impl, binder, action, owner.choices(), happening);
}

/// Calls `f(durative action)` with the durative action of the open action `open` (its binding a row of the task's
/// `repository`), its binding the binder's.
template<typename Policy, typename F>
auto with_open(typename Policy::Impl& impl, typename Policy::Binder binder, const formalism::Repository& repository, const OpenAction& open, F&& f)
{
    const auto row = urd::resolve(open.action, repository);
    Policy::bind(binder, row);
    return with_running_durative_action(Policy::action_of(impl, row), std::forward<F>(f));
}

/// Puts the binding of the timed effect `enabled` (its open action's, extended by the objects its start recorded) into
/// the binder's binding.
template<typename Policy, typename Row>
void bind_enabled(typename Policy::Impl& impl, typename Policy::Binder binder, Row row, const TimelineBuilder& parts, const EnabledEffect& enabled)
{
    Policy::bind(binder, row);
    for (std::uint32_t i = 0; i < enabled.count; ++i)
        Policy::binding(impl, binder).push_back(std::get<urd::index<formalism::Object>>(parts.enabled_objects[enabled.first + i]));
}

/// Keeps the binder's binding (the action binding) as the objects its effects apply in.
template<typename Policy>
std::span<const urd::index<formalism::Object>>
keep_objects(typename Policy::Impl& impl, TransitionWorkspace<typename Policy::Kind>& workspace, typename Policy::Binder binder)
{
    auto& objects = workspace.transition_objects;
    objects.clear();
    for (const auto object : Policy::binding(impl, binder))
        objects.push_back(object);
    return std::span<const urd::index<formalism::Object>>(objects);
}

/**
 * Over-all conditions and the monitor
 */

/// Fills an outcome of a successor by writing the applied state into a state builder of `repository`, the one the
/// successor is written into (not closed under the axioms).
template<TaskKind Kind>
auto building(const StateRepository<Kind>& repository)
{
    return [&repository](auto apply, auto& outcome) { return build_outcome(repository, outcome, apply); };
}

/// Fills a deterministic successor (its single outcome) by writing the applied state into its state builder.
inline auto writing()
{
    return [](auto apply, auto& out) { return write_outcome(out, apply); };
}

/// Whether every open durative action's over-all condition holds in `state` (an outcome's, closed under the axioms).
template<typename Policy>
bool over_all_conditions_hold(typename Policy::Impl& impl, typename Policy::Binder binder, const StateBuilderView<typename Policy::Kind>& state)
{
    using Kind = typename Policy::Kind;
    const auto context = StateContext<Kind>(*state.context().task(), state);
    for (const auto& open : urd::record(context.timeline()).open)
        if (!with_open<Policy>(impl, binder, *state.context().task()->repository(), open, [&](auto part) { return holds(binder, part.over_all(), context); }))
            return false;
    return true;
}

/// Disables the timed effects of the successor `state` (whose temporal part is `parts`) whose over-all part fails in it
/// (the stepper's monitor). Whether the open actions' over-all conditions hold is the axiom step's to say (applicable).
template<typename Policy, typename State>
bool monitor_open_actions(typename Policy::Impl& impl,
                          typename Policy::Binder binder,
                          const StateRepository<typename Policy::Kind>& repository,
                          const State& state,
                          TimelineBuilder& parts)
{
    using Kind = typename Policy::Kind;
    if (parts.enabled.empty())
        return true;
    const auto context = StateContext<Kind>(repository, state);
    const auto removed =
        std::ranges::remove_if(parts.enabled,
                               [&](const EnabledEffect& enabled)
                               {
                                   const auto open = std::ranges::find_if(parts.open, [&](const OpenAction& each) { return each.start == enabled.start; });
                                   const auto row = urd::resolve(open->action, *repository.task()->repository());
                                   bind_enabled<Policy>(impl, binder, row, parts, enabled);
                                   return !with_running_durative_action(
                                       Policy::action_of(impl, row),
                                       [&](auto part) { return holds(binder, part.timed_effects()[enabled.effect.value].over_all_condition(), context); });
                               });
    parts.enabled.erase(removed.begin(), removed.end());
    return true;
}

/**
 * Transitions
 */

/// The distributions of the choices of `owner` (an action, or a durative action's end) whose instances fire, as `firing`
/// gives an effect's bindings (a unit set where its environment has none).
template<typename Policy, typename Owner, typename Firing>
OutcomeRange outcome_set(typename Policy::Impl& impl,
                         TransitionWorkspace<typename Policy::Kind>& workspace,
                         typename Policy::Binder binder,
                         formalism::ActionVariantView<typename Policy::Kind> action,
                         Owner owner,
                         Firing& firing)
{
    workspace.outcome_distributions.clear();
    workspace.outcome_builder.clear();
    if constexpr (formalism::has_nature_choices<typename urd::view_kind<Owner>::type>)
    {
        auto own = [&](formalism::ConditionalEffectView<typename Policy::Kind> effect, auto apply) { firing(action, effect, apply); };
        return workspace.outcome_builder.build(workspace.outcome_distributions, action, owner.choices(), Policy::binding(impl, binder), own);
    }
    else
        return workspace.outcome_distributions.unit();
}

template<typename Policy, typename Binding>
bool binding_applies(typename Policy::Impl& impl,
                     TransitionWorkspace<typename Policy::Kind>& workspace,
                     const NodeBuilderView<typename Policy::Kind>& node,
                     Binding binding)
{
    using Kind = typename Policy::Kind;
    const auto action = Policy::action_of(impl, binding);
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    const auto binder = Policy::binder(impl);
    Policy::bind(binder, binding);
    if (!holds(binder, formalism::condition_of(action), state_context))
        return false;
    const auto objects = keep_objects<Policy>(impl, workspace, binder);
    const auto part = BoundEffects<Kind> { action, formalism::effects_of(action), objects };
    auto firing = [&](formalism::ActionVariantView<Kind> effect_action, formalism::ConditionalEffectView<Kind> effect, auto apply)
    { Policy::for_each_firing_binding(impl, binder, effect_action, effect, state_context, apply); };
    return collect(std::span<const BoundEffects<Kind>>(&part, 1),
                   std::span<const BoundPick<Kind>> {},
                   state_context,
                   binder,
                   ForEachFiringBinding<Kind>(firing),
                   workspace.happening.effects,
                   workspace.families);
}

/// Writes into `out` the successor of `node` by the happening labeled `label`: each joint outcome of `set` applies
/// `effects` and its picks for the bindings `firing` gives, then adds the happening to the temporal parts (the happening's
/// reads given, its writes the effects fired), its outcome filled by `make(apply, outcome, valid)`; failed where the
/// temporal network becomes inconsistent.
template<typename Policy, typename Label, typename Firing, typename Recording, typename Make, typename Out>
void apply_transition(typename Policy::Impl& impl,
                      TransitionWorkspace<typename Policy::Kind>& workspace,
                      bool temporal_task,
                      typename Policy::Binder binder,
                      const StateRepository<typename Policy::Kind>& repository,
                      const StateContext<typename Policy::Kind>& context,
                      const Label& label,
                      std::span<const BoundEffects<typename Policy::Kind>> effects,
                      OutcomeRange set,
                      Firing& firing,
                      const TemporalStepper::Kind& temporal,
                      Recording& recording,
                      Make make,
                      Out& out)
{
    using Kind = typename Policy::Kind;
    const auto for_each_firing_binding = ForEachFiringBinding<Kind>(firing);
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
            return collect(effects, bound(picks), context, binder, for_each_firing_binding, workspace.happening.effects, workspace.families);
        },
        [&](auto picks, auto& outcome)
        {
            const auto picked = bound(picks);
            return make(
                [&](auto& state)
                {
                    if (picks.data() != collected)
                    {
                        collected = picks.data();
                        static_cast<void>(collect(effects, picked, context, binder, for_each_firing_binding, workspace.happening.effects, workspace.families));
                    }
                    auto accumulators = apply_fired_effects(context, workspace.happening.effects, state);
                    auto& happening = workspace.happening;
                    const auto scheduled =
                        !temporal_task
                        || workspace.stepper.add(
                            urd::built(state.timeline),
                            repository.template get<StateSymbolRepository>(),
                            happening,
                            temporal,
                            accumulators,
                            [&](TimelineBuilder& parts) { return monitor_open_actions<Policy>(impl, Policy::monitor_binder(impl), repository, state, parts); },
                            recording);
                    return Applied { accumulators, scheduled };
                },
                outcome);
        });
}

/// A start's enabled timed effects: those whose start part holds now in `state`, for each binding of their variables,
/// with the objects that extend the action binding; each one's start and over-all parts read.
template<typename Policy, typename Part>
void enable_timed_effects(typename Policy::Impl& impl,
                          TransitionWorkspace<typename Policy::Kind>& workspace,
                          typename Policy::Binder binder,
                          formalism::ActionVariantView<typename Policy::Kind> action,
                          Part part,
                          const StateContext<typename Policy::Kind>& state,
                          Happening& happening,
                          TemporalStepper::Start& start)
{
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

/// The row of an action binding a transition's label names: a ground action's own row, a lifted binding as it is.
template<typename Binding>
auto label_row(Binding binding)
{
    if constexpr (std::same_as<Binding, formalism::ActionVariantView<GroundTag>>)
        return formalism::row_of(binding);
    else
        return binding;
}

/// Writes into `out` the successor of applying the instantaneous action of `binding`, or of starting its durative one
/// (none if its duration's bounds admit none or it can never end): its effects apply where their conditions hold (?duration
/// the duration its bounds fix), its timed effects whose start part holds are enabled.
template<typename Policy, typename Binding, typename Recording, typename Make, typename Out>
void action_transition(typename Policy::Impl& impl,
                       TransitionWorkspace<typename Policy::Kind>& workspace,
                       bool temporal_task,
                       typename Policy::Binder binder,
                       const NodeBuilderView<typename Policy::Kind>& node,
                       const StateRepository<typename Policy::Kind>& repository,
                       Binding binding,
                       Recording& recording,
                       Make make,
                       Out& out)
{
    using Kind = typename Policy::Kind;
    const auto action = Policy::action_of(impl, binding);
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    Policy::bind(binder, binding);
    const auto objects = keep_objects<Policy>(impl, workspace, binder);

    auto& happening = workspace.happening;
    happening.clear();
    // What it reads: only the temporal stepper orders a happening by it.
    if (temporal_task)
    {
        add_reads(formalism::condition_of(action), binder, happening.reads);
        read_effects<Policy>(impl, binder, action, formalism::effects_of(action), happening);
        std::visit([&](auto record) { read_owner_choices<Policy>(impl, binder, action, formalism::instantaneous_of(record), happening); }, action.variant());
    }

    // Its label: the binding's row (a ground action's own).
    const auto label = [&](auto& transition) { build_action_transition(transition, repository.builders(), label_row(binding)); };
    auto temporal = TemporalStepper::Kind {};
    auto applicable = true;
    // Its effects' context: a start's ?duration the duration its bounds fix.
    auto context = state_context;
    std::visit(
        [&]<typename V>(V record)
        {
            if constexpr (formalism::is_durative_action_record<typename urd::view_kind<V>::type>)
            {
                const auto& part = record;
                const auto bounds = duration_bounds(part.start_bounds(), [&](auto bound) { return value_of(bound, state_context, binder); });
                applicable = bounds.has_value() && Policy::can_end(impl, binder, part, state_context);
                if (!applicable)
                    return;
                if (const auto fixed = formalism::Bound::point(bounds->first, bounds->second); fixed.has_value())
                    context = state_context.with_duration(*fixed);
                // The state's open actions name it by its key: a borrowed binding interned.
                auto& start = temporal.template emplace<TemporalStepper::Start>(
                    TemporalStepper::Start { .action = Policy::intern(impl, binding), .min_duration = bounds->first, .max_duration = bounds->second });
                add_reads(part.over_all(), binder, happening.over_all);
                enable_timed_effects<Policy>(impl, workspace, binder, action, part, state_context, happening, start);
            }
        },
        action.variant());

    if (!applicable)
        start_successor(out, repository, label);
    else
    {
        auto firing = [&](formalism::ActionVariantView<Kind> effect_action, formalism::ConditionalEffectView<Kind> effect, auto apply)
        { Policy::for_each_firing_binding(impl, binder, effect_action, effect, context, apply); };
        const auto set =
            std::visit([&](auto record) { return outcome_set<Policy>(impl, workspace, binder, action, formalism::instantaneous_of(record), firing); },
                       action.variant());
        workspace.transition_parts.clear();
        workspace.transition_parts.push_back(BoundEffects<Kind> { action, formalism::effects_of(action), objects });
        apply_transition<Policy>(impl,
                                 workspace,
                                 temporal_task,
                                 binder,
                                 repository,
                                 context,
                                 label,
                                 std::span<const BoundEffects<Kind>>(workspace.transition_parts),
                                 set,
                                 firing,
                                 temporal,
                                 recording,
                                 make,
                                 out);
    }
}

/// Writes into `out` the successor of ending the open durative action at position `open` (none if its duration's bounds
/// at its end admit none or its end's condition does not hold): its end's effects and choices apply for the bindings of
/// their variables whose conditions hold, and the timed effects its start enabled for those whose end part holds; it
/// reads its over-all condition up to here. ?duration is the duration its start fixed.
template<typename Policy, typename Recording, typename Make, typename Out>
void end_transition(typename Policy::Impl& impl,
                    TransitionWorkspace<typename Policy::Kind>& workspace,
                    typename Policy::Binder binder,
                    const NodeBuilderView<typename Policy::Kind>& node,
                    const StateRepository<typename Policy::Kind>& repository,
                    std::uint32_t open,
                    Recording& recording,
                    Make make,
                    Out& out)
{
    using Kind = typename Policy::Kind;
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    const auto& parent_parts = urd::record(state_context.timeline());
    const auto& open_action = parent_parts.open[open];
    const auto& task_repository = *node.context().task()->repository();
    const auto row = urd::resolve(open_action.action, task_repository);
    const auto label = [&](auto& transition) { build_end_transition(transition, repository.builders(), row, open); };
    with_open<Policy>(impl,
                      binder,
                      task_repository,
                      open_action,
                      [&](auto part)
                      {
                          const auto end = part.end();
                          const auto bounds = duration_bounds(
                              part.end_bounds(),
                              [&](auto bound) { return value_of(bound, state_context, binder); },
                              open_action.min_duration,
                              open_action.max_duration);
                          if (!bounds || !holds(binder, end.condition(), state_context))
                          {
                              start_successor(out, repository, label);
                              return;
                          }
                          const auto action = Policy::action_of(impl, row);
                          const auto objects = keep_objects<Policy>(impl, workspace, binder);
                          const auto timed_effects = part.timed_effects();
                          // Its effects' context: ?duration the duration its start fixed.
                          const auto fixed = formalism::Bound::point(open_action.min_duration, open_action.max_duration);
                          const auto effect_context = fixed.has_value() ? state_context.with_duration(*fixed) : state_context;
                          // An end effect's bindings: its static extensions whose condition holds; a timed effect's: those its
                          // start enabled whose end part holds.
                          auto firing = [&](formalism::ActionVariantView<Kind> effect_action, formalism::ConditionalEffectView<Kind> effect, auto apply)
                          {
                              const auto context = context_of(effect_context, binder);
                              const auto timed = std::ranges::find(timed_effects, effect, [](auto each) { return each.effect(); });
                              if (timed != timed_effects.end())
                              {
                                  const auto position = static_cast<std::uint32_t>(timed - timed_effects.begin());
                                  for (const auto& enabled : parent_parts.enabled)
                                      if (enabled.start == open_action.start && enabled.effect.value == position)
                                      {
                                          bind_enabled<Policy>(impl, binder, row, parent_parts, enabled);
                                          if (is_applicable(effect.condition(), context))
                                              apply();
                                      }
                                  Policy::bind(binder, row);
                                  return;
                              }
                              Policy::for_each_static_binding(impl,
                                                              binder,
                                                              effect_action,
                                                              effect,
                                                              [&]
                                                              {
                                                                  if (is_applicable(effect.condition(), context))
                                                                      apply();
                                                              });
                          };

                          auto& happening = workspace.happening;
                          happening.clear();
                          add_reads(end.condition(), binder, happening.reads);
                          add_reads(part.over_all(), binder, happening.reads);
                          read_effects<Policy>(impl, binder, action, end.effects(), happening);
                          read_owner_choices<Policy>(impl, binder, action, end, happening);
                          // The timed effects its start enabled, in their bindings (and their over-all parts, read up to here).
                          for (const auto& enabled : parent_parts.enabled)
                              if (enabled.start == open_action.start)
                              {
                                  bind_enabled<Policy>(impl, binder, row, parent_parts, enabled);
                                  const auto timed = timed_effects[enabled.effect.value];
                                  add_reads(timed.effect().condition(), binder, happening.reads);
                                  add_reads(timed.over_all_condition(), binder, happening.reads);
                              }
                          Policy::bind(binder, row);

                          const auto set = outcome_set<Policy>(impl, workspace, binder, action, end, firing);
                          workspace.transition_parts.clear();
                          workspace.transition_parts.push_back(BoundEffects<Kind> { action, end.effects(), objects });
                          workspace.transition_parts.push_back(BoundEffects<Kind> { action, timed_effects, objects });
                          const auto temporal =
                              TemporalStepper::Kind(TemporalStepper::End { .open = open, .min_duration = bounds->first, .max_duration = bounds->second });
                          apply_transition<Policy>(impl,
                                                   workspace,
                                                   /* an end: temporal */ true,
                                                   binder,
                                                   repository,
                                                   effect_context,
                                                   label,
                                                   std::span<const BoundEffects<Kind>>(workspace.transition_parts),
                                                   set,
                                                   firing,
                                                   temporal,
                                                   recording,
                                                   make,
                                                   out);
                      });
}

/// Writes into `out` the successor of the task's initial outcomes from `node`, the initial node (PPDDL's probabilistic
/// initial effects; the environment's successor checks that it is): each effect picks one of its
/// outcomes by its probability, independently of the others (a mixture per effect, their product), and each joint pick is
/// an outcome whose state is the node's with the picked outcomes' deletes, then their adds (an add wins, as in PDDL), then
/// their values; nothing else changes, its accumulators the node's. A task without probabilistic initial effects has one
/// outcome, the node's state. Its label is the initial transition.
template<TaskKind Kind, typename Make, typename Out>
void initial_transition(const NodeBuilderView<Kind>& node, const StateRepository<Kind>& repository, Make make, Out& out)
{
    const auto& task = *node.context().task();
    auto& fdr = *task.fdr_context();
    const auto source_state = node.state().unpack();
    const auto accumulators = node.accumulators();
    const auto label = [&](auto& transition) { build_initial_transition(transition, repository.builders()); };

    // The outcomes of each probabilistic initial effect, by effect.
    auto choices = std::vector<std::vector<formalism::InitialOutcomeView>>();
    for (const auto outcome : task.task().initial_outcomes())
    {
        if (choices.size() <= outcome.choice())
            choices.resize(outcome.choice() + 1);
        choices[outcome.choice()].push_back(outcome);
    }
    // ponytail: the distributions built per call (a task has one initial distribution: no workspace kept for it).
    auto distributions = OutcomeDistributions<formalism::InitialOutcomeView> {};
    auto probabilities = std::vector<ygg::float_t>();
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
            return make(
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
                },
                outcome);
        });
}

}  // namespace tyr::planning

#endif
