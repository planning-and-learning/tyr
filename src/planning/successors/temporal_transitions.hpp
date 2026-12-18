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
#include "tyr/formalism/planning/effect_binder.hpp"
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
#include "tyr/planning/successors/firing.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"

#include <algorithm>
#include <cassert>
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
                                                reads.terms.insert(leaf.index());
                                        });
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

/// Collects the timed initial literals of one time into `fired` (emptied first): their deletes and adds (an add after a
/// delete of the same fact wins, as in PDDL).
inline void collect_timed_literals(formalism::TimedLiteralView timed_literal, FiredEffects& fired)
{
    fired.clear();
    for (const auto fact : timed_literal.del_facts())
        fired.add_delete(urd::data<formalism::FDRFact<formalism::FluentTag>>(fact.variable().index(), fact.value()));
    for (const auto fact : timed_literal.add_facts())
        fired.add_add(urd::data<formalism::FDRFact<formalism::FluentTag>>(fact.variable().index(), fact.value()));
}

/// What a stepper records nothing into (TemporalStepper::add): a ScheduleRecorder's operations, each doing nothing.
struct NoRecording
{
    void record(const TemporalNetworkBuilderView& /*step*/) {}

    void end(Timepoint /*start*/, Timepoint /*end*/) {}

    void project(std::span<const Timepoint> /*kept*/) {}
};

/// Adds happenings to a state's timeline: the new timepoint, ordered after the frontier timepoints it interferes
/// with (separated by epsilon), a duration (an end) or a fixed time (a timed initial literal), then the frontier updated,
/// the network projected onto the origin, the open actions' starts and the frontier's timepoints, renumbered canonically,
/// each row keeping only its bounds into the anchors (the origin and the open actions' starts). Its projection draws its
/// lists from its own buffers.
class TemporalStepper
{
public:
    /// How the new happening relates to the timeline, one per kind of transition: an instantaneous action applied (nothing
    /// beyond its reads and writes); a durative one started (its action binding, its duration bounds, and the timed
    /// effects its start part enabled, its start the new timepoint); an open action ended (its position, and the bounds its duration constraints timed at the end give,
    /// evaluated now); the next timed initial literals (their time, and how many happen at it).
    struct Apply
    {
    };

    struct Start
    {
        ActionRowKey action;
        formalism::Bound min_duration = formalism::Bound { 0, false };
        formalism::Bound max_duration = formalism::unbounded;
        std::span<const EnabledEffectBuilder> enabled {};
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
    };

    using Kind = std::variant<Apply, Start, End, TimedLiterals>;

    /// Adds `happening` to `timeline`: false if the network becomes inconsistent (the happening cannot be scheduled).
    /// The total-time of `accumulators` (the successor's) becomes the latest earliest time of a happening so far (it is
    /// the parent's on entry), a strict one epsilon inside its bound (TemporalNetwork::earliest_time). The network is
    /// stepped with its origin at time 0 and stored with it at its origin_time (the task has `timed_literals`). Once the open
    /// actions are updated, `monitor(timeline)` disables the timed effects whose over-all part fails; then what the state no
    /// longer reads goes.
    /// `recording` (a ScheduleRecorder, or NoRecording) records the step's network before it is projected, the action it
    /// ends, and the projection. Its network and open actions are read through `symbols`, built from `rows` (a state
    /// repository's builder storage) and, projected, interned into `symbols`.
    template<typename Rows, typename Literals, typename Monitor, typename Recording>
        requires TemporalNetworkRowSource<Rows, StateSymbolRepository> && OpenActionSource<Rows, StateSymbolRepository>
    [[nodiscard]] bool add(TimelineBuilder& timeline,
                           StateSymbolRepository& symbols,
                           Rows& rows,
                           Literals timed_literals,
                           const Happening& happening,
                           const Kind& kind,
                           Accumulators& accumulators,
                           Monitor monitor,
                           Recording& recording)
    {
        auto& network = timeline.network;
        expand(network, symbols, rows);  // its rows built first
        build(timeline, symbols, rows);
        shift_origin(network, -origin_time(timeline.next_timed_literal, timed_literals.size(), accumulators.total_time));
        const auto now = add_timepoint(network, rows);
        if (!timeline.order(happening, now))
            return false;  // after what it interferes with
        if (!bound(timeline, kind, now))
            return false;  // an end's duration, a timed literal's time
        recording.record(TemporalNetworkBuilderView(&network, &symbols));
        if (const auto* end = std::get_if<End>(&kind))
            recording.end(urd::built(timeline.open[end->open]).start, now);
        record(timeline, rows, happening, kind, now);
        monitor(timeline);  // timed effects' over-all timeline
        const auto read = TemporalNetworkBuilderView(&network, &symbols);
        accumulators.total_time = std::max(accumulators.total_time, read.makespan());
        // Projection can drop the latest happening. Keep which deadlines it crossed in the state's identity.
        timeline.due_timed_literals_end =
            due_timed_literals_end(timed_literals, std::max(timeline.next_timed_literal, timeline.due_timed_literals_end), accumulators.total_time);
        project(timeline, read, recording);
        shift_origin(timeline.network, origin_time(timeline.next_timed_literal, timed_literals.size(), accumulators.total_time));
        intern(timeline, symbols, rows);
        return true;
    }

private:
    /// The bounds `kind` puts on the new timepoint `now`: an end's duration (its open action's bounds, tightened by its
    /// duration constraints timed at the end), a timed literal's time. False if inconsistent.
    [[nodiscard]] static bool bound(TimelineBuilder& timeline, const Kind& kind, Timepoint now)
    {
        if (const auto* end = std::get_if<End>(&kind))
        {
            const auto& open = urd::built(timeline.open[end->open]);
            return timeline.network.constrain_between(open.start,
                                                   now,
                                                   formalism::Bound::tighter_lower(open.min_duration, end->min_duration),
                                                   formalism::Bound::tighter_upper(open.max_duration, end->max_duration));
        }
        if (const auto* timed = std::get_if<TimedLiterals>(&kind))
            return timeline.network.constrain_between(Timepoint(0), now, formalism::Bound { timed->time, false }, formalism::Bound { timed->time, false });
        return true;
    }

    /// Records the happening at `now`: the frontier follows it, a start opens its action (which protects its over-all
    /// variables), an end closes its action (and so releases them), timed literals advance the next one.
    template<OpenActionSource<StateSymbolRepository> Source>
    void record(TimelineBuilder& timeline, Source& source, const Happening& happening, const Kind& kind, Timepoint now) const
    {
        const auto* end = std::get_if<End>(&kind);
        timeline.frontier.record(happening, now);
        if (const auto* start = std::get_if<Start>(&kind))
        {
            timeline.frontier.protect(happening, now);
            open_action(timeline, source, start->action, now, start->min_duration, start->max_duration, start->enabled, happening.over_all);
        }
        else if (end != nullptr)
        {
            timeline.frontier.end_invariants(happening, now);
            timeline.close_action(end->open);
        }
        else if (std::holds_alternative<TimedLiterals>(kind))
            timeline.next_timed_literal = TimedLiteralPosition(timeline.next_timed_literal.value + 1);
    }

    /// Keeps the origin, the open actions' starts and the frontier's timepoints, numbered in a canonical order: the anchors
    /// first (the origin, then the open actions by (action, bounds, start's window)), then the frontier's lists
    /// (Frontier::sort). Of their bounds only those into an anchor stay (TemporalNetworkBuilder::project), so a
    /// timepoint's window counts its latest time only where it is an anchor: the order reads only what is kept.
    template<typename Recording>
    void project(TimelineBuilder& timeline, const TemporalNetworkBuilderView& network, Recording& recording)
    {
        // A timepoint's window: its latest time only where it is an anchor (the origin, an open action's start).
        auto windows = m_buffers.draw<urd::Store<urd::sequence<Window>>>();
        windows->clear();
        for (std::uint32_t t = 0; t < network.timepoints(); ++t)
            windows->push_back(Window(network.earliest(Timepoint(t)), formalism::unbounded));
        const auto anchor = [&](Timepoint timepoint) { (*windows)[timepoint.value].second = network.latest(timepoint); };
        anchor(Timepoint(0));
        for (const auto& open : timeline.open)
            anchor(urd::built(open).start);
        timeline.sort(*windows);
        // Each timepoint kept and its new number, numbered as they are first kept: the old ones in their new order are its keys.
        auto kept = m_buffers.draw<KeptTimepoints>();
        static_cast<void>(keep(*kept, Timepoint(0)));
        timeline.renumber_timepoints(*kept);
        const auto old_timepoints = kept->keys();
        auto kept_rows = m_buffers.draw<urd::Store<urd::sequence<urd::child<TemporalNetworkRow, StateSymbolRepository>>>>();
        auto gathered = m_buffers.draw<urd::Store<urd::sequence<formalism::Bound>>>();
        // Renumbered, the anchors are the first timepoints: the origin, then the open actions' starts, in their order.
        for (std::uint32_t i = 0; i < timeline.open.size(); ++i)
            assert(urd::built(timeline.open[i]).start == Timepoint(i + 1));
        planning::project(timeline.network, old_timepoints, static_cast<std::uint32_t>(timeline.open.size()) + 1, *kept_rows, *gathered);
        recording.project(old_timepoints);
    }

    /// The lists a projection works on.
    using ProjectionBuffers = ygg::Buffers<KeptTimepoints,
                                           urd::Store<urd::sequence<urd::child<TemporalNetworkRow, StateSymbolRepository>>>,
                                           urd::Store<urd::sequence<formalism::Bound>>,
                                           urd::Store<urd::sequence<Window>>>;

    ProjectionBuffers m_buffers;
};

/// The successor of the next timed initial literals (those of the earliest time not yet reached; none if all happened):
/// one happening at their fixed time, its writes their FDR variables; failed where it does not fit the temporal network
/// (an open over-all condition is the axiom step's to check; `monitor(state, timeline)` disables the timed effects whose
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
    const auto timed_literal = timed_literals[next.value];
    const auto temporal = TemporalStepper::Kind(TemporalStepper::TimedLiterals { .time = timed_literal.time() });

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
                                     collect_timed_literals(timed_literal, happening.effects);
                                     auto accumulators = apply_fired_effects(state_context, happening.effects, state);
                                     const auto scheduled = workspace.stepper.add(
                                         urd::built(state.timeline),
                                         repository.template get<StateSymbolRepository>(),
                                         repository.builders(),
                                         timed_literals,
                                         happening,
                                         temporal,
                                         accumulators,
                                         [&](TimelineBuilder& timeline) { return monitor(state, timeline); },
                                         recording);
                                     return Applied { accumulators, scheduled };
                                 });
        });
}

}

#endif
