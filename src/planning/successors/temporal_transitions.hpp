// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_TEMPORAL_TRANSITIONS_HPP_
#define TYR_SRC_PLANNING_TEMPORAL_TRANSITIONS_HPP_

#include "outcome_distributions.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/expression_fold.hpp"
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
#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/temporal_network_view.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/states/timeline_parts.hpp"
#include "tyr/planning/successors/effect_binder.hpp"
#include "tyr/planning/successors/firing.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <tuple>
#include <urd/repr/maps/ordered_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/repr/values/sparse_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/buffers.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// Adds the fluent function terms a ground function expression reads to `reads`.
inline void add_fluent_terms(formalism::FunctionExpressionView<GroundTag> expression, Reads& reads)
{
    formalism::for_each_leaf<GroundTag>(expression,
                                        [&]<typename Leaf>(const Leaf& leaf)
                                        {
                                            if constexpr (std::same_as<Leaf, formalism::FunctionTermView<GroundTag, formalism::FluentTag>>)
                                                reads.terms.push_back(leaf.index());
                                        });
}

/// Adds what a ground condition reads to `reads`: its facts' FDR variables, its numeric constraints' fluent function
/// terms, and every variable where it has a derived literal.
inline void add_reads(formalism::ConjunctiveConditionView<GroundTag> condition, Reads& reads)
{
    for (const auto fact : condition.positive_facts())
        reads.variables.push_back(fact.variable().index());
    for (const auto fact : condition.negative_facts())
        reads.variables.push_back(fact.variable().index());
    if (!condition.derived_literals().empty())
        reads.every_variable = true;
    for (const auto constraint : condition.numeric_constraints())
    {
        add_fluent_terms(constraint.left_operand(), reads);
        add_fluent_terms(constraint.right_operand(), reads);
    }
}

/// The bounds `bounds` (a DurationBounds view) give a duration, each `evaluate(expression)`: the tightest lower (0 at
/// least) and upper, each strict where a strict duration constraint gives it (< or >). None where they and `min`/`max`
/// (the duration's bounds so far: an open action's; none for a start) admit no duration.
template<typename Bounds, typename Evaluate>
std::optional<std::pair<formalism::Bound, formalism::Bound>>
duration_bounds(Bounds bounds, Evaluate evaluate, formalism::Bound min = formalism::Bound { 0, false }, formalism::Bound max = formalism::unbounded)
{
    auto result = std::pair { formalism::Bound { 0, false }, formalism::unbounded };
    const auto add = [&](auto expressions, bool is_upper, bool strict)
    {
        for (const auto expression : expressions)
        {
            const auto value = formalism::Bound { evaluate(expression), strict };
            if (is_upper)
                result.second = formalism::Bound::tighter_upper(result.second, value);
            else
                result.first = formalism::Bound::tighter_lower(result.first, value);
        }
    };
    add(bounds.min(), false, false);
    add(bounds.strict_min(), false, true);
    add(bounds.max(), true, false);
    add(bounds.strict_max(), true, true);
    if (!formalism::Bound::admits(formalism::Bound::tighter_lower(min, result.first), formalism::Bound::tighter_upper(max, result.second)))
        return std::nullopt;
    return result;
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

/// Collects timed initial literals [begin, end) into `fired` (emptied first): what their happening does, the negative
/// ones deletes and the positive ones adds, in FDR form (an add after a delete of the same fact wins, as in PDDL).
template<typename TimedLiterals, typename Fdr>
void collect_timed_literals(TimedLiterals timed_literals, std::uint32_t begin, std::uint32_t end, Fdr& fdr, FiredEffects& fired)
{
    fired.clear();
    for (auto i = begin; i < end; ++i)
    {
        const auto literal = timed_literals[i].literal();
        const auto fact = fdr.fact(literal.atom());
        const auto data = urd::data<formalism::FDRFact<formalism::FluentTag>>(fact.variable().index(), fact.value());
        if (literal.polarity())
            fired.add_add(data);
        else
            fired.add_delete(data);
    }
}

/// Adds happenings to a state's temporal parts: the new timepoint, ordered after the frontier timepoints it interferes
/// with (separated by epsilon), a duration (an end) or a fixed time (a timed initial literal), then the frontier updated,
/// the network projected onto the origin, the open actions' starts and the frontier's timepoints, renumbered canonically,
/// each row keeping only its bounds into the anchors (the origin and the open actions' starts). Its projection draws its
/// lists from its own buffers.
/// What a stepper records nothing into (TemporalStepper::add): a ScheduleRecorder's operations, each doing nothing.
struct NoRecording
{
    void record(const TemporalNetworkBuilderView& /*step*/) {}

    void end(Timepoint /*start*/, Timepoint /*end*/) {}

    void project(std::span<const Timepoint> /*kept*/) {}
};

class TemporalStepper
{
public:
    /// How the new happening relates to the parts, one per kind of transition: an instantaneous action applied (nothing
    /// beyond its reads and writes); a durative one started (its action binding, its duration bounds, and the timed
    /// effects its start part enabled: each its effect and the range of `enabled_objects` its objects are, its start the
    /// new timepoint); an open action ended (its position, and the bounds its duration constraints timed at the end give,
    /// evaluated now); the next timed initial literals (their time, and how many happen at it).
    struct Apply
    {
    };

    struct Start
    {
        ActionRowKey action;
        formalism::Bound min_duration = formalism::Bound { 0, false };
        formalism::Bound max_duration = formalism::unbounded;
        std::span<const EnabledEffect> enabled {};
        std::span<const urd::index<formalism::Object>> enabled_objects {};
    };

    struct End
    {
        std::uint32_t open = 0;
        formalism::Bound min_duration = formalism::Bound { 0, false };
        formalism::Bound max_duration = formalism::unbounded;
    };

    struct TimedLiterals
    {
        ygg::float_t time = 0;
        std::uint32_t count = 0;
    };

    using Kind = std::variant<Apply, Start, End, TimedLiterals>;

    /// Adds `happening` to `parts`: false if the network becomes inconsistent (the happening cannot be scheduled).
    /// The total-time of `accumulators` (the successor's) becomes the latest earliest time of a happening so far (it is
    /// the parent's on entry), a strict one epsilon inside its bound (TemporalNetwork::earliest_time). The network is
    /// stepped with its origin at time 0 and stored with it at its origin_time (the task has `timed_literals`). Once the open
    /// actions are updated, `monitor(parts)` disables the timed effects whose over-all part fails; then what the state no
    /// longer reads goes.
    /// `recording` (a ScheduleRecorder, or NoRecording) records the step's network before it is projected, the action it
    /// ends, and the projection. Its network is read through `symbols`, its new rows drawn from `rows` (a state
    /// repository's builder storage) and, projected, interned into `symbols`.
    template<TemporalNetworkRowSource<StateSymbolRepository> Rows, typename Monitor, typename Recording>
    [[nodiscard]] bool add(TimelineBuilder& parts,
                           StateSymbolRepository& symbols,
                           Rows& rows,
                           std::size_t timed_literals,
                           const Happening& happening,
                           const Kind& kind,
                           Accumulators& accumulators,
                           Monitor monitor,
                           Recording& recording)
    {
        auto& network = parts.network;
        expand(network, symbols, rows);
        shift_origin(network, -origin_time(parts.next_timed_literal, timed_literals, accumulators.total_time));
        const auto now = add_timepoint(network, rows);
        if (!parts.order(happening, now))
            return false;  // after what it interferes with
        if (!bound(parts, kind, now))
            return false;  // an end's duration, a timed literal's time
        recording.record(TemporalNetworkBuilderView(&network, &symbols));
        if (const auto* end = std::get_if<End>(&kind))
            recording.end(parts.open[end->open].start, now);
        record(parts, happening, kind, now);
        monitor(parts);  // timed effects' over-all parts
        const auto read = TemporalNetworkBuilderView(&network, &symbols);
        accumulators.total_time = std::max(accumulators.total_time, read.makespan());
        project(parts, read, recording);
        shift_origin(parts.network, origin_time(parts.next_timed_literal, timed_literals, accumulators.total_time));
        intern(parts.network, symbols, rows);
        return true;
    }

private:
    /// The bounds `kind` puts on the new timepoint `now`: an end's duration (its open action's bounds, tightened by its
    /// duration constraints timed at the end), a timed literal's time. False if inconsistent.
    [[nodiscard]] static bool bound(TimelineBuilder& parts, const Kind& kind, Timepoint now)
    {
        if (const auto* end = std::get_if<End>(&kind))
        {
            const auto& open = parts.open[end->open];
            return parts.network.constrain_between(open.start,
                                                   now,
                                                   formalism::Bound::tighter_lower(open.min_duration, end->min_duration),
                                                   formalism::Bound::tighter_upper(open.max_duration, end->max_duration));
        }
        if (const auto* timed = std::get_if<TimedLiterals>(&kind))
            return parts.network.constrain_between(Timepoint(0), now, formalism::Bound { timed->time, false }, formalism::Bound { timed->time, false });
        return true;
    }

    /// Records the happening at `now`: the frontier follows it, a start opens its action (protecting its over-all
    /// variables), an end closes its action (releasing them), timed literals advance the next one.
    void record(TimelineBuilder& parts, const Happening& happening, const Kind& kind, Timepoint now) const
    {
        const auto* end = std::get_if<End>(&kind);
        if (end != nullptr)
            parts.frontier.release(parts.open[end->open].start);
        parts.frontier.record(happening, now);
        if (const auto* start = std::get_if<Start>(&kind))
        {
            parts.frontier.protect(happening, now);
            parts.open_action(start->action, now, start->min_duration, start->max_duration, start->enabled, start->enabled_objects);
        }
        else if (end != nullptr)
            parts.close_action(end->open);
        else if (const auto* timed = std::get_if<TimedLiterals>(&kind))
            parts.next_timed_literal = TimedLiteralPosition(parts.next_timed_literal.value + timed->count);
    }

    /// Keeps the origin, the open actions' starts and the frontier's timepoints, numbered in a canonical order: the anchors
    /// first (the origin, then the open actions by (action, bounds, start's window)), then the frontier's lists
    /// (Frontier::sort). Of their bounds only those into an anchor stay (TemporalNetworkBuilder::project), so a
    /// timepoint's window counts its latest time only where it is an anchor: the order reads only what is kept.
    template<typename Recording>
    void project(TimelineBuilder& parts, const TemporalNetworkBuilderView& network, Recording& recording)
    {
        const auto is_anchor = [&](Timepoint timepoint)
        { return timepoint == Timepoint(0) || std::ranges::any_of(parts.open, [&](const OpenAction& open) { return open.start == timepoint; }); };
        auto windows = m_buffers.draw<urd::Store<urd::sequence<Window>>>();
        windows->clear();
        for (std::uint32_t t = 0; t < network.timepoints(); ++t)
            windows->push_back(Window(network.earliest(Timepoint(t)), is_anchor(Timepoint(t)) ? network.latest(Timepoint(t)) : formalism::unbounded));
        parts.sort(*windows);
        // Each timepoint kept and its new number, numbered as they are first kept: the old ones in their new order are its keys.
        auto kept = m_buffers.draw<KeptTimepoints>();
        static_cast<void>(keep(*kept, Timepoint(0)));
        parts.renumber_timepoints(*kept);
        const auto old_timepoints = kept->keys();
        auto kept_rows = m_buffers.draw<urd::Store<urd::sequence<urd::child<TemporalNetworkRow, StateSymbolRepository>>>>();
        auto gathered = m_buffers.draw<urd::Store<urd::sequence<formalism::Bound>>>();
        // Renumbered, the anchors are the first timepoints: the origin, then the open actions' starts.
        planning::project(parts.network, old_timepoints, static_cast<std::uint32_t>(parts.open.size()) + 1, *kept_rows, *gathered);
        recording.project(old_timepoints);
        auto objects = m_buffers.draw<urd::Store<urd::sequence<urd::index<formalism::Object>>>>();
        parts.sort_enabled(*objects);
    }

    /// The lists a projection works on.
    using ProjectionBuffers = ygg::Buffers<KeptTimepoints,
                                           urd::Store<urd::sequence<urd::index<formalism::Object>>>,
                                           urd::Store<urd::sequence<urd::child<TemporalNetworkRow, StateSymbolRepository>>>,
                                           urd::Store<urd::sequence<formalism::Bound>>,
                                           urd::Store<urd::sequence<Window>>>;

    ProjectionBuffers m_buffers;
};

/// The successor of the next timed initial literals (those of the earliest time not yet reached; none if all happened):
/// one happening at their fixed time, its writes their FDR variables; failed where it does not fit the temporal network
/// (an open over-all condition is the axiom step's to check; `monitor(state, parts)` disables the timed effects whose
/// over-all part fails). The total-time the successor accumulates is the makespan. Written into `out`.
template<TaskKind Kind, typename Workspace, typename Monitor, typename Recording, typename Out>
void timed_literal_transition(Workspace& workspace,
                              const NodeBuilderView<Kind>& node,
                              const StateRepository<Kind>& repository,
                              Monitor monitor,
                              Recording& recording,
                              Out& out)
{
    const auto& task = *node.context().task();
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    const auto timed_literals = task.task().timed_literals();
    const auto label = [&](auto& transition) { build_timed_literal_transition(transition, repository.builders()); };
    const auto next = state_context.timeline().next_timed_literal();
    if (next.value >= timed_literals.size())
    {
        start_successor(out, repository, label);
        return;
    }
    const auto [begin, end] = next_timed_literals(timed_literals, next);
    const auto temporal = TemporalStepper::Kind(TemporalStepper::TimedLiterals { .time = timed_literals[begin].time(), .count = end - begin });
    auto& fdr = *task.fdr_context();

    auto& distributions = workspace.outcome_distributions;
    distributions.clear();
    const auto set = distributions.unit();
    write_successor(
        out,
        repository,
        label,
        distributions,
        set,
        [](auto /*picks*/) { return true; },
        [&](auto /*picks*/, auto& outcome)
        {
            return build_outcome(repository,
                                 outcome,
                                 [&](planning::StateBuilder<Kind>& state)
                                 {
                                     // The parent's facts, numeric values and temporal part with the literals applied; their writes the happening's.
                                     auto& happening = workspace.happening;
                                     happening.clear();
                                     collect_timed_literals(timed_literals, begin, end, fdr, happening.effects);
                                     auto accumulators = apply_fired_effects(state_context, happening.effects, state);
                                     const auto scheduled = workspace.stepper.add(
                                         urd::built(state.timeline),
                                         repository.template get<StateSymbolRepository>(),
                                         repository.builders(),
                                         timed_literals.size(),
                                         happening,
                                         temporal,
                                         accumulators,
                                         [&](TimelineBuilder& parts) { return monitor(state, parts); },
                                         recording);
                                     return Applied { accumulators, scheduled };
                                 });
        });
}

}

#endif
