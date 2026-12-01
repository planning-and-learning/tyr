// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_TEMPORAL_TRANSITIONS_HPP_
#define TYR_SRC_PLANNING_TEMPORAL_TRANSITIONS_HPP_

#include "outcome_distributions.hpp"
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
#include "tyr/planning/states/renumbering.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/symbolic_cases.hpp"
#include "tyr/planning/successors/symbolic_scope.hpp"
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

/// The bounds of a duration: the tightest lower bound (0 at least) and the tightest upper bound (formalism::Bound::
/// tighter_lower, tighter_upper), each strict where a strict duration constraint gives it (< or >), each bound
/// `evaluate_bound(expression)` (a node of `scope`'s pool). A bound that depends on a duration not fixed yet bounds nothing here:
/// `scope` commits it as a constraint on ?duration instead.
template<typename Bounds, typename EvaluateBound>
std::pair<formalism::Bound, formalism::Bound>
duration_bounds(Bounds lower, Bounds strict_lower, Bounds upper, Bounds strict_upper, EvaluateBound evaluate_bound, SymbolicScope* scope)
{
    auto bounds = std::pair { formalism::Bound { 0, false }, formalism::unbounded };
    const auto add = [&](auto expressions, bool is_upper, bool strict)
    {
        using enum formalism::BooleanOperatorKind;
        for (const auto expression : expressions)
        {
            const auto bound = evaluate_bound(expression);
            const auto value = scope->number_of(bound);
            if (!value.has_value())
                static_cast<void>(scope->apply(is_upper ? (strict ? Lt : Le) : (strict ? Gt : Ge), scope->duration_value(), bound, Commit {}));
            else if (is_upper)
                bounds.second = formalism::Bound::tighter_upper(bounds.second, formalism::Bound { *value, strict });
            else
                bounds.first = formalism::Bound::tighter_lower(bounds.first, formalism::Bound { *value, strict });
        }
    };
    add(lower, false, false);
    add(strict_lower, false, true);
    add(upper, true, false);
    add(strict_upper, true, true);
    return bounds;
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
        formalism::Bound min_duration = formalism::Bound { 0, false };
        formalism::Bound max_duration = formalism::unbounded;
        /// TIMED_LITERAL: its time, and how many timed initial literals happen at it.
        ygg::float_t time = 0;
        std::uint32_t timed_literals = 0;
        /// END: the bounds its duration constraints timed at the end give (evaluated now).
        formalism::Bound end_min_duration = formalism::Bound { 0, false };
        formalism::Bound end_max_duration = formalism::unbounded;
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
        if (!bound(parts, kind, now))
            return false;  // an end's duration, a timed literal's time
        record(parts, happening, kind, now);
        if (!monitor(parts))
            return false;  // over-all conditions
        if (!parts.fold_constraints())
            return false;  // the duration constraints the network can hold
        parts.fold_fixed_durations();  // the durations fixed since: numbers
        parts.settle_pending_total_cost(accumulators.total_cost);
        accumulators.total_time = std::max(accumulators.total_time, network.makespan());
        if (m_recorder != nullptr)
            m_recorder->record(parts);
        project(parts);
        return true;
    }

    /// Records each happening it adds into `recorder` (none: nothing recorded), a plan's replay to schedule it.
    void set_recorder(ScheduleRecorder* recorder) noexcept { m_recorder = recorder; }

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
                                                   formalism::Bound::tighter_lower(open.min_duration, kind.end_min_duration),
                                                   formalism::Bound::tighter_upper(open.max_duration, kind.end_max_duration));
        }
        if (kind.kind == TransitionKind::TIMED_LITERAL)
            return parts.network.constrain_between(Timepoint(0), now, formalism::Bound { kind.time, false }, formalism::Bound { kind.time, false });
        return true;
    }

    /// Records the happening at `now`: the frontier follows it, a start opens its action (protecting its over-all
    /// variables), an end closes its action (releasing them), timed literals advance the next one.
    void record(TimelineBuilder& parts, const Happening& happening, const Kind& kind, Timepoint now) const
    {
        if (kind.kind == TransitionKind::END)
            parts.frontier.release(parts.open[kind.open].start);
        parts.frontier.record(happening, now);
        if (kind.kind == TransitionKind::START)
        {
            parts.frontier.protect(happening, now);
            parts.open_action(kind.action, now, kind.min_duration, kind.max_duration, kind.enabled, kind.enabled_objects);
        }
        else if (kind.kind == TransitionKind::END)
            parts.close_action(kind.open, now);
        else if (kind.kind == TransitionKind::TIMED_LITERAL)
            parts.next_timed_literal = TimedLiteralPosition(parts.next_timed_literal.value + kind.timed_literals);
    }

    /// Keeps the origin, the open actions' starts and the frontier's timepoints, numbered in a canonical order: the open
    /// actions by (action, bounds, start's window), then the frontier's lists (Frontier::sort).
    void project(TimelineBuilder& parts)
    {
        const auto& network = parts.network;
        parts.sort([&](Timepoint t) { return std::pair(network.earliest(t), network.latest(t)); });
        parts.compact_symbolic(m_buffers);
        auto timepoints = m_buffers.draw<Renumbering<Timepoint>>();
        timepoints->assign(network.size());
        const auto keep = [&](Timepoint t) { return timepoints->keep(t); };
        static_cast<void>(keep(Timepoint(0)));
        parts.renumber_timepoints(keep);
        auto bounds = m_buffers.draw<TemporalNetworkBuilder::Bounds>();
        parts.network.project(std::span<const Timepoint>(timepoints->kept), *bounds);
        if (m_recorder != nullptr)
            m_recorder->project(std::span<const Timepoint>(timepoints->kept));
        parts.sort_enabled(m_buffers);
    }

    /// The lists a projection works on.
    using ProjectionBuffers = ygg::Buffers<Renumbering<Timepoint>,
                                           Renumbering<DurationPosition>,
                                           urd::Store<urd::sequence<SymbolicNodePosition>>,
                                           urd::Store<urd::sequence<urd::index<formalism::Object>>>,
                                           urd::Store<urd::sequence<DurationVariable>>,
                                           SymbolicNodes,
                                           TemporalNetworkBuilder::Bounds>;

    ProjectionBuffers m_buffers;
    ScheduleRecorder* m_recorder = nullptr;
};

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
                    evaluator.scheduled = evaluator.stepper.add(state.timeline,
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
