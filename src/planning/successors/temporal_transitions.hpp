// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_TEMPORAL_TRANSITIONS_HPP_
#define TYR_SRC_PLANNING_TEMPORAL_TRANSITIONS_HPP_

#include "outcome_distributions.hpp"
#include "symbolic_nodes.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/expression_fold.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/monitor_program.hpp"
#include "tyr/planning/successors/symbolic_cases.hpp"
#include "tyr/planning/successors/symbolic_scope.hpp"
#include "tyr/planning/successors/duration_constraints.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <tuple>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vector>
#include <yggdrasil/core/buffers.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// The fluent function terms a ground function expression reads.
template<typename Out>
void add_fluent_terms(formalism::FunctionExpressionView<GroundTag> expression, Out& out)
{
    formalism::for_each_leaf<GroundTag>(expression,
                                        [&]<typename Leaf>(const Leaf& leaf)
                                        {
                                            if constexpr (std::same_as<Leaf, formalism::FunctionTermView<GroundTag, formalism::FluentTag>>)
                                                out.push_back(static_cast<std::uint32_t>(leaf.index().value));
                                        });
}

/// The FDR variables and fluent function terms a ground condition reads (a derived literal: every variable).
template<typename Vars, typename Terms>
void add_reads(formalism::ConjunctiveConditionView<GroundTag> condition, Vars& variables, Terms& terms)
{
    for (const auto fact : condition.positive_facts())
        variables.push_back(static_cast<std::uint32_t>(fact.variable().index().value));
    for (const auto fact : condition.negative_facts())
        variables.push_back(static_cast<std::uint32_t>(fact.variable().index().value));
    if (!condition.derived_literals().empty())
        variables.push_back(every_variable);
    for (const auto constraint : condition.numeric_constraints())
    {
        add_fluent_terms(constraint.left_operand(), terms);
        add_fluent_terms(constraint.right_operand(), terms);
    }
}

/// The bounds of a duration: the tightest lower bound (0 at least) and the tightest upper bound (TemporalBound::
/// tighter_lower, tighter_upper), each strict where a strict duration constraint gives it (< or >), each bound
/// `evaluate_bound(expression)` (a node of `scope`'s pool). A bound that depends on a duration not fixed yet bounds nothing here:
/// `scope` commits it as a constraint on ?duration instead.
template<typename Bounds, typename EvaluateBound>
std::pair<TemporalBound, TemporalBound>
duration_bounds(Bounds lower, Bounds strict_lower, Bounds upper, Bounds strict_upper, EvaluateBound evaluate_bound, SymbolicScope* scope)
{
    auto bounds = std::pair { TemporalBound { 0, false }, temporal_unbounded };
    const auto add = [&](auto expressions, bool is_upper, bool strict)
    {
        using enum formalism::BooleanOperatorKind;
        for (const auto expression : expressions)
        {
            const auto bound = evaluate_bound(expression);
            const auto value = scope->number_of(bound);
            if (!value.has_value())
                static_cast<void>(scope->apply(is_upper ? (strict ? Lt : Le) : (strict ? Gt : Ge), scope->duration(), bound, Commit {}));
            else if (is_upper)
                bounds.second = TemporalBound::tighter_upper(bounds.second, TemporalBound { *value, strict });
            else
                bounds.first = TemporalBound::tighter_lower(bounds.first, TemporalBound { *value, strict });
        }
    };
    add(lower, false, false);
    add(strict_lower, false, true);
    add(upper, true, false);
    add(strict_upper, true, true);
    return bounds;
}

/// The value bounds fix a duration at: equal, neither strict.
inline std::optional<ygg::float_t> fixed_by(TemporalBound min_duration, TemporalBound max_duration)
{
    if (!min_duration.strict && !max_duration.strict && min_duration.value == max_duration.value)
        return min_duration.value;
    return std::nullopt;
}

/// The next timed initial literals of a task from `next` on (those before it happened): those of the earliest time not
/// yet reached (the task lists them by time), as [next, end).
template<typename TimedLiterals>
std::pair<std::uint32_t, std::uint32_t> next_timed_literals(TimedLiterals timed_literals, TimedLiteralPosition next)
{
    auto end = next.value;
    while (end < timed_literals.size() && timed_literals[end].time() == timed_literals[next.value].time())
        ++end;
    return { next.value, end };
}

/// Applies timed initial literals [begin, end) to `state` (a copy of `parent`'s facts): their deletes, then their adds (an
/// add after a delete of the same fact wins, as in PDDL), each in FDR form; their FDR variables are the happening's writes.
template<typename TimedLiterals, typename Builder, typename Parent, typename Fdr>
void apply_timed_literals(TimedLiterals timed_literals,
                          std::uint32_t begin,
                          std::uint32_t end,
                          Builder& state,
                          const Parent& parent,
                          Fdr& fdr,
                          Happening& happening)
{
    for (const auto polarity : { false, true })
        for (auto i = begin; i < end; ++i)
        {
            const auto literal = timed_literals[i].literal();
            if (literal.polarity() != polarity)
                continue;
            const auto fact = fdr.fact(literal.atom());
            const auto variable = fact.variable().index();
            happening.writes.push_back(static_cast<std::uint32_t>(variable.value));
            if (polarity)
                state.set(fact);
            else if (parent.fact_storage().get(variable) == fact.value())
                state.set(urd::data<formalism::FDRFact<formalism::FluentTag>> { variable, formalism::FDRValue::none() });
        }
}

/// Adds happenings to a state's temporal parts: the new timepoint, ordered after the frontier timepoints it interferes
/// with (separated by epsilon), a duration (an end) or a fixed time (a timed initial literal), then the frontier updated,
/// the network projected onto the origin, the open actions' starts and the frontier's timepoints, and renumbered
/// canonically. Its projection draws its lists from its own buffers.
class TemporalStepper
{
public:
    /// How the new happening relates to the parts.
    struct Kind
    {
        TransitionKind kind = TransitionKind::APPLY;
        /// END: the position of the open action it ends.
        std::uint32_t open = 0;
        /// START: the action binding and its duration bounds.
        ActionRowKey action;
        TemporalBound min_duration = TemporalBound { 0, false };
        TemporalBound max_duration = temporal_unbounded;
        /// TIMED_LITERAL: its time, and how many timed initial literals happen at it.
        ygg::float_t time = 0;
        std::uint32_t timed_literals = 0;
        /// END: the bounds its duration constraints timed at the end give (evaluated now).
        TemporalBound end_min_duration = TemporalBound { 0, false };
        TemporalBound end_max_duration = temporal_unbounded;
        /// START: the timed effects its start part enabled (each its effect and the range of `enabled_objects` its objects
        /// are; its start is the new timepoint).
        std::span<const EnabledEffect> enabled {};
        std::span<const urd::index<formalism::Object>> enabled_objects {};
    };

    /// Adds `happening` to `parts`: false if the network becomes inconsistent (the happening cannot be scheduled).
    /// The total-time of `accumulators` (the successor's) becomes the latest earliest time of a happening so far (it is
    /// the parent's on entry), a strict one epsilon inside its bound (TemporalNetwork::earliest_time). Once the open
    /// actions are updated, `monitor(parts)` commits what their over-all conditions require of the new state and
    /// disables the timed effects whose over-all part fails (false: an over-all condition fails); then the constraints
    /// over at most one duration fold into the network, the part of total-cost the durations fixed since make a number
    /// moves into its accumulator, and what the state no longer reads goes.
    template<typename Monitor>
    [[nodiscard]] bool add(TimelineBuilder& parts, const Happening& happening, const Kind& kind, Accumulators& accumulators, Monitor monitor)
    {
        auto& network = parts.network;
        const auto now = network.add_timepoint();
        if (!parts.frontier.order(network, happening, now))
            return false;  // after what it interferes with
        if (m_ordered && !parts.frontier.follow(network, now, m_simultaneous))
            return false;  // the states follow in time (PDDL 3)
        if (!bound(parts, kind, now))
            return false;  // an end's duration, a timed literal's time
        record(parts, happening, kind, now);
        if (!monitor(parts))
            return false;  // over-all conditions, formulas over the state trajectory
        if (!fold_symbolic_constraints(parts))
            return false;  // the duration constraints the network can hold
        substitute(parts.nodes, [&](DurationPosition variable) { return fixed_duration(parts, variable); });  // fixed since: numbers
        settle_pending_total_cost(parts, accumulators.total_cost);
        accumulators.total_time = std::max(accumulators.total_time, network.makespan());
        if (m_recorder != nullptr)
            m_recorder->record(parts);
        project(parts);
        return true;
    }

    /// Records each happening it adds into `recorder` (none: nothing recorded), a plan's replay to schedule it.
    void set_recorder(ScheduleRecorder* recorder) noexcept { m_recorder = recorder; }

    /// Whether the states follow in time (a task with formulas over the state trajectory): each happening at the latest
    /// one or after it, the latest kept on the frontier (Frontier::latest).
    void set_ordered(bool ordered) noexcept { m_ordered = ordered; }

    /// Whether the next happening it adds is at the time of the latest one (else after it), where the states follow in
    /// time.
    void set_simultaneous(bool simultaneous) noexcept { m_simultaneous = simultaneous; }

private:
    /// The bounds `kind` puts on the new timepoint `now`: an end's duration (its open action's bounds, tightened by its
    /// duration constraints timed at the end), a timed literal's time. False if inconsistent.
    [[nodiscard]] static bool bound(TimelineBuilder& parts, const Kind& kind, Timepoint now)
    {
        if (kind.kind == TransitionKind::END)
        {
            const auto& open = parts.open[kind.open];
            return parts.network.constrain_between(open.start,
                                                   now,
                                                   TemporalBound::tighter_lower(open.min_duration, kind.end_min_duration),
                                                   TemporalBound::tighter_upper(open.max_duration, kind.end_max_duration));
        }
        if (kind.kind == TransitionKind::TIMED_LITERAL)
            return parts.network.constrain_between(Timepoint(0), now, TemporalBound { kind.time, false }, TemporalBound { kind.time, false });
        return true;
    }

    /// Records the happening at `now`: the frontier follows it, a start opens its action (protecting its over-all
    /// variables), an end closes its action (releasing them), timed literals advance the next one.
    void record(TimelineBuilder& parts, const Happening& happening, const Kind& kind, Timepoint now) const
    {
        if (kind.kind == TransitionKind::END)
            parts.frontier.release(parts.open[kind.open].start);
        parts.frontier.record(happening, now);
        if (m_ordered)
            parts.frontier.latest = now;
        if (kind.kind == TransitionKind::START)
        {
            parts.frontier.protect(happening, now);
            open_action(parts, kind, now);
        }
        else if (kind.kind == TransitionKind::END)
            close_action(parts, kind.open, now);
        else if (kind.kind == TransitionKind::TIMED_LITERAL)
            parts.next_timed_literal = TimedLiteralPosition(parts.next_timed_literal.value + kind.timed_literals);
    }

    /// Opens the action a start at `now` starts: its duration, its bounds, the timed effects its start part enabled.
    static void open_action(TimelineBuilder& parts, const Kind& kind, Timepoint now)
    {
        const auto duration = DurationPosition(static_cast<DurationPosition::value_type>(parts.durations.size()));
        parts.durations.push_back(DurationVariable { now, open_end });
        parts.open.push_back(OpenAction { kind.action, now, kind.min_duration, kind.max_duration, duration });
        for (const auto& enabled : kind.enabled)
        {
            const auto first = static_cast<std::uint32_t>(parts.enabled_objects.size());
            for (std::uint32_t i = 0; i < enabled.count; ++i)
                parts.enabled_objects.push_back(kind.enabled_objects[enabled.first + i]);
            parts.enabled.push_back(EnabledEffect { now, enabled.effect, first, enabled.count });
        }
    }

    /// Closes the open action at position `open`, ended at `now`: its duration ends, its enabled timed effects go.
    static void close_action(TimelineBuilder& parts, std::uint32_t open, Timepoint now)
    {
        const auto& action = parts.open[open];
        parts.durations[action.duration.value].end = now;
        const auto start = action.start;
        const auto ended = std::ranges::remove_if(parts.enabled, [&](const EnabledEffect& enabled) { return enabled.start == start; });
        parts.enabled.erase(ended.begin(), ended.end());
        parts.open.erase(parts.open.begin() + static_cast<std::ptrdiff_t>(open));
    }

    /// Keeps the origin, the open actions' starts and the frontier's timepoints, numbered in a canonical order: the open
    /// actions by (action, bounds, start's window), then the frontier's lists (Frontier::sort).
    void project(TimelineBuilder& parts)
    {
        const auto& network = parts.network;
        const auto window = [&](Timepoint t) { return std::pair(network.earliest(t), network.latest(t)); };
        std::ranges::sort(parts.open,
                          [&](const OpenAction& a, const OpenAction& b)
                          {
                              return std::tuple(a.action, a.min_duration, a.max_duration, window(a.start))
                                     < std::tuple(b.action, b.min_duration, b.max_duration, window(b.start));
                          });
        parts.frontier.sort(window);

        auto renumbered = m_buffers.draw<Renumbering<Timepoint>>();
        auto kept = m_buffers.draw<Renumbering<Timepoint>>();
        renumbered->assign(network.size(), unassigned<Timepoint>);
        const auto keep = [&](Timepoint t)
        {
            auto& renumber = (*renumbered)[t.value];
            if (renumber == unassigned<Timepoint>)
            {
                renumber = Timepoint(static_cast<Timepoint::value_type>(kept->size()));
                kept->push_back(t);
            }
            return renumber;
        };
        compact_symbolic(parts);
        static_cast<void>(keep(Timepoint(0)));
        for (auto& open : parts.open)
            open.start = keep(open.start);
        parts.frontier.renumber(keep);
        for (auto& duration : parts.durations)
        {
            duration.start = keep(duration.start);
            if (duration.end != open_end)
                duration.end = keep(duration.end);
        }
        for (auto& enabled : parts.enabled)
            enabled.start = keep(enabled.start);
        auto bounds = m_buffers.draw<TemporalNetworkBuilder::Bounds>();
        parts.network.project(*kept, *bounds);
        if (m_recorder != nullptr)
            m_recorder->project(std::span<const Timepoint>(*kept));

        sort_enabled(parts);
    }

    /// Keeps the durations the open actions and the symbolic values and constraints read, and the expression nodes these
    /// read (each distinct node once), numbered in the order they are first read: the open actions' durations, then the
    /// values (by function term), the pending part of total-cost, then the constraints (each distinct one once).
    void compact_symbolic(TimelineBuilder& parts)
    {
        auto duration_map = m_buffers.draw<Renumbering<DurationPosition>>();
        auto durations = m_buffers.draw<urd::Store<urd::sequence<DurationVariable>>>();
        duration_map->assign(parts.durations.size(), unassigned<DurationPosition>);
        // The new position of a duration the state keeps.
        const auto keep_duration = [&](DurationPosition duration)
        {
            auto& renumber = (*duration_map)[duration.value];
            if (renumber == unassigned<DurationPosition>)
            {
                renumber = DurationPosition(static_cast<DurationPosition::value_type>(durations->size()));
                durations->push_back(parts.durations[duration.value]);
            }
            return renumber;
        };
        for (auto& open : parts.open)
            open.duration = keep_duration(open.duration);

        auto node_map = m_buffers.draw<Renumbering<SymbolicNodePosition>>();
        auto nodes = m_buffers.draw<SymbolicNodes>();
        node_map->assign(parts.nodes.size(), unassigned_node);
        // The new position of a node the state keeps, its operands first: an equal node kept already.
        const auto copy_node = [&](SymbolicNodePosition node)
        { return import_expression(parts.nodes, node, *nodes, 0, std::span<SymbolicNodePosition>(*node_map), keep_duration); };
        for (auto& value : parts.values)
            value.node = copy_node(value.node);
        if (parts.pending_total_cost.has_value())
            parts.pending_total_cost = copy_node(*parts.pending_total_cost);
        auto kept = std::size_t { 0 };
        for (std::size_t i = 0; i < parts.constraints.size(); ++i)
        {
            auto constraint = parts.constraints[i];
            constraint.left = copy_node(constraint.left);
            constraint.right = copy_node(constraint.right);
            const auto earlier = std::span<const SymbolicConstraint>(parts.constraints).first(kept);
            if (std::ranges::find(earlier, constraint) == earlier.end())
                parts.constraints[kept++] = constraint;
        }
        parts.constraints.resize(kept);
        parts.nodes.swap(*nodes);
        parts.durations.assign(durations->begin(), durations->end());
    }

    /// A position not renumbered yet: its type's greatest.
    template<typename P>
    static constexpr P unassigned = P(std::numeric_limits<typename P::value_type>::max());

    /// Orders the enabled effects by (start, effect, objects), their objects laid out in that order.
    void sort_enabled(TimelineBuilder& parts)
    {
        const auto objects_of = [&](const EnabledEffect& enabled) { return std::span(parts.enabled_objects).subspan(enabled.first, enabled.count); };
        // An object as its child holds it: its key (a timeline's objects are interned, never built).
        const auto key = [](const auto& object) { return std::get<urd::index<formalism::Object>>(object); };
        std::ranges::sort(parts.enabled,
                          [&](const EnabledEffect& a, const EnabledEffect& b)
                          {
                              if (a.start != b.start || a.effect != b.effect)
                                  return std::pair(a.start, a.effect) < std::pair(b.start, b.effect);
                              return std::ranges::lexicographical_compare(objects_of(a), objects_of(b), {}, key, key);
                          });
        auto objects = m_buffers.draw<urd::Store<urd::sequence<urd::index<formalism::Object>>>>();
        for (auto& enabled : parts.enabled)
        {
            const auto first = static_cast<std::uint32_t>(objects->size());
            for (const auto& object : objects_of(enabled))
                objects->push_back(key(object));
            enabled.first = first;
        }
        parts.enabled_objects.assign(objects->begin(), objects->end());
    }

    /// Positions of type P renumbered (a map from old to new) or kept.
    template<typename P>
    using Renumbering = urd::Store<urd::sequence<P>>;
    /// Those, and the other lists a projection works on.
    using ProjectionBuffers = ygg::Buffers<Renumbering<Timepoint>,
                                           Renumbering<DurationPosition>,
                                           Renumbering<SymbolicNodePosition>,
                                           urd::Store<urd::sequence<urd::index<formalism::Object>>>,
                                           urd::Store<urd::sequence<DurationVariable>>,
                                           SymbolicNodes,
                                           TemporalNetworkBuilder::Bounds>;

    ProjectionBuffers m_buffers;
    ScheduleRecorder* m_recorder = nullptr;
    bool m_ordered = false;
    bool m_simultaneous = false;
};

/// Steps the monitors of a successor being written (`state`: the parent's storages, the transition's effects applied,
/// before its happening joins the temporal network) through the parent's state (`parent`, closed under the axioms), and
/// counts the violations of the precondition preferences of the action the transition of kind `kind` applies, starts or
/// ends: `binding(objects) -> std::optional<action>` names it, its binding's objects written into `objects` (asked only
/// where the task has precondition preferences). In a temporal task (`stepper`), the happening is after the parent's or
/// at its time (the case's side; then the parent is no state of the trajectory: PDDL 3 reads one state per time, and the
/// monitors stay as they are). False where the successor is a dead end: a hard formula over the state trajectory can no
/// longer hold, or the transition's case cannot meet what the formulas require of the time. A task without formulas and
/// preferences steps nothing.
template<TaskKind Kind, typename Builder, typename Binding>
bool monitor_successor(const StateContext<Kind>& parent,
                       TransitionKind kind,
                       Builder& state,
                       const Binding& binding,
                       const MonitorProgram& program,
                       SymbolicCases& cases,
                       SuccessorBuffers& buffers,
                       TemporalStepper* stepper)
{
    if (program.empty())
        return true;
    if (program.has_monitors())
    {
        auto simultaneous = false;
        if (stepper != nullptr)
        {
            constexpr auto none = Timepoint(std::numeric_limits<Timepoint::value_type>::max());
            simultaneous = cases.decide(none, none, 0, false);
            stepper->set_simultaneous(simultaneous);
        }
        if (!simultaneous
            && !step_monitors(parent,
                              state.monitors,
                              program,
                              MonitorTime { stepper != nullptr ? &state.timeline : nullptr, &cases }))
            return false;
    }
    if (kind == TransitionKind::TIMED_LITERAL)
        return true;
    auto objects = buffers.draw<std::vector<std::uint32_t>>();
    const auto action = binding(*objects);
    if (!action.has_value())
        return true;
    // Its precondition preferences where it applies or starts; a durative action's at its end where it ends.
    std::visit(
        [&]<typename V>(V concrete)
        {
            if constexpr (formalism::is_durative_action_record<typename urd::view_kind<V>::type>)
            {
                if (kind == TransitionKind::END)
                {
                    count_preference_violations(parent, concrete.end_preferences(), *objects, state.monitors, program);
                    return;
                }
            }
            count_preference_violations(parent, formalism::instantaneous_of(concrete).preferences(), *objects, state.monitors, program);
        },
        action->variant());
    return true;
}

/// The action or durative action a label's interned binding names, its objects (its parameters') written into `objects`.
template<TaskKind Kind>
std::optional<formalism::ActionVariantView<LiftedTag>> label_action(const Task<Kind>& task, const urd::data<Transition>& label, std::vector<std::uint32_t>& objects)
{
    if (!label.binding.has_value())
        return std::nullopt;
    const auto row = urd::resolve(label.binding.value(), *task.repository());
    const auto action = row.relation();
    const auto values = row.template get<urd::index<formalism::Object>>();
    for (std::size_t i = 0; i < action.arity() && i < std::ranges::size(values); ++i)
        objects.push_back(static_cast<std::uint32_t>(values[i].value));
    return action;
}

/// The action or durative action of a binding (an action row's, or a lifted binding applied borrowed: its objects), its
/// objects (its parameters') written into `objects`.
template<std::ranges::sized_range Objects>
std::optional<formalism::ActionVariantView<LiftedTag>>
borrowed_action(formalism::ActionVariantView<LiftedTag> action, const Objects& binding, std::vector<std::uint32_t>& objects)
{
    auto position = std::size_t { 0 };
    for (const auto object : binding)
    {
        if (position++ == action.arity())
            break;
        objects.push_back(static_cast<std::uint32_t>(object.value));
    }
    return action;
}

/// The successor of the next timed initial literals (those of the earliest time not yet reached; none if all happened):
/// one happening at their fixed time, its writes their FDR variables; failed where it does not fit the temporal network
/// (an open over-all condition is the axiom step's to check; `monitor(state, parts)` commits what they require of
/// values that depend on durations). The total-time the successor accumulates is the makespan. Written into `out`.
template<TaskKind Kind, typename Evaluator, typename Monitor, typename Make, typename Out>
void timed_literal_transition(Evaluator& evaluator, const NodeBuilderView<Kind>& node, Monitor monitor, Make make, Out& out)
{
    const auto& task = *node.context().task();
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    const auto timed_literals = task.task().timed_literals();
    const auto label = urd::data<Transition>(TransitionKind::TIMED_LITERAL, {}, 0, std::span<const std::uint8_t>(evaluator.case_sides));
    const auto next = state_context.timeline().next_timed_literal();
    if (next.value >= timed_literals.size())
    {
        start_successor(out, node.context(), label);
        return;
    }
    const auto [begin, end] = next_timed_literals(timed_literals, next);
    auto temporal = TemporalStepper::Kind {};
    temporal.kind = TransitionKind::TIMED_LITERAL;
    temporal.time = timed_literals[begin].time();
    temporal.timed_literals = end - begin;
    auto& fdr = *task.fdr_context();

    auto& distributions = evaluator.outcome_distributions;
    distributions.clear();
    const auto set = distributions.unit();
    write_successor(
        out,
        node.context(),
        label,
        distributions,
        set,
        [](auto /*picks*/) { return true; },
        [&](auto /*picks*/, auto& outcome)
        {
            return make(
                [&](urd::builder<planning::State<Kind>, StateRepository<Kind>>& state)
                {
                    // The parent's facts, numeric values and temporal part, then the literals.
                    const auto none = std::array<formalism::ConditionalEffectListView<GroundTag>, 0> {};
                    auto accumulators = evaluator.executor.apply_effects_unregistered(state_context,
                                                                                      std::span<const formalism::ConditionalEffectListView<GroundTag>>(none),
                                                                                      std::span<const formalism::ConditionalEffectView<GroundTag>> {},
                                                                                      std::span<const formalism::ConditionalEffectListView<GroundTag>> {},
                                                                                      state,
                                                                                      evaluator.successor_delta);
                    auto& happening = evaluator.happening;
                    happening.clear();
                    apply_timed_literals(timed_literals, begin, end, state, state_context, fdr, happening);
                    compute_state_delta(state_context, StateContext<Kind> { node.context(), state }, evaluator.successor_delta);
                    evaluator.scheduled = monitor_successor(
                                              state_context,
                                              TransitionKind::TIMED_LITERAL,
                                              state,
                                              [](std::vector<std::uint32_t>&) { return std::optional<formalism::ActionVariantView<LiftedTag>>(); },
                                              *evaluator.monitors,
                                              evaluator.cases,
                                              evaluator.buffers,
                                              &evaluator.stepper)
                                          && evaluator.stepper.add(state.timeline,
                                                                   happening,
                                                                   temporal,
                                                                   accumulators,
                                                                   [&](TimelineBuilder& parts) { return monitor(state, parts); });
                    return accumulators;
                },
                outcome,
                [&evaluator] { return evaluator.scheduled; });
        });
}

}

#endif
