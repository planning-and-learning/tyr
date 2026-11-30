// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_TEMPORAL_TRANSITIONS_HPP_
#define TYR_SRC_PLANNING_TEMPORAL_TRANSITIONS_HPP_

#include "outcome_distributions.hpp"
#include "tyr/declarations.hpp"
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
#include "tyr/planning/states/storages/temporal_network.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"
#include "tyr/planning/successors/monitor_program.hpp"
#include "tyr/planning/successors/symbolic.hpp"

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
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// The variable a derived condition reads: every one (derived atoms follow from any fluent).
inline constexpr std::uint32_t every_variable = std::numeric_limits<std::uint32_t>::max();

/// What a happening reads and writes: FDR variables and fluent function terms. Over-all variables (a start's) become
/// protected until the action ends. Pooled: clear() keeps the buffers.
struct Happening
{
    urd::Store<urd::sequence<std::uint32_t>> reads;
    urd::Store<urd::sequence<std::uint32_t>> numeric_reads;
    urd::Store<urd::sequence<std::uint32_t>> over_all;
    urd::Store<urd::sequence<std::uint32_t>> numeric_over_all;
    urd::Store<urd::sequence<std::uint32_t>> writes;
    urd::Store<urd::sequence<std::uint32_t>> numeric_writes;

    void clear()
    {
        reads.clear();
        numeric_reads.clear();
        over_all.clear();
        numeric_over_all.clear();
        writes.clear();
        numeric_writes.clear();
    }
};

/// The fluent function terms a ground function expression reads.
template<typename Out>
void add_fluent_terms(formalism::FunctionExpressionView<GroundTag> expression, Out& out)
{
    std::visit(
        [&]<typename E>(const E& part)
        {
            if constexpr (std::same_as<E, formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
                add_fluent_terms(part.operand(), out);
            else if constexpr (std::same_as<E, formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                add_fluent_terms(part.left_operand(), out);
                add_fluent_terms(part.right_operand(), out);
            }
            else if constexpr (std::same_as<E, formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                for (const auto arg : part.operands())
                    add_fluent_terms(arg, out);
            }
            else if constexpr (std::same_as<E, formalism::FunctionTermView<GroundTag, formalism::FluentTag>>)
                out.push_back(static_cast<std::uint32_t>(part.index().value));
        },
        expression);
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
/// `evaluate_bound(expression)` (a SymbolicTerm). A bound that depends on a duration not fixed yet bounds nothing here:
/// `scope` (which it then has) commits it as a constraint on ?duration instead.
template<typename Bounds, typename EvaluateBound>
std::pair<TemporalBound, TemporalBound>
duration_bounds(Bounds lower, Bounds strict_lower, Bounds upper, Bounds strict_upper, EvaluateBound evaluate_bound, SymbolicScope* scope)
{
    auto min_duration = TemporalBound { 0, false };
    auto max_duration = TemporalNetwork::unbounded;
    const auto bound = [&](auto expression, formalism::BooleanOperatorKind comparator, auto tighten)
    {
        const auto term = evaluate_bound(expression);
        if (term.constant)
            tighten(term.value);
        else
            static_cast<void>(scope->commit(comparator, scope->duration(), term));
    };
    for (const auto each : lower)
        bound(each,
              formalism::BooleanOperatorKind::Ge,
              [&](ygg::float_t value) { min_duration = TemporalBound::tighter_lower(min_duration, TemporalBound { value, false }); });
    for (const auto each : strict_lower)
        bound(each,
              formalism::BooleanOperatorKind::Gt,
              [&](ygg::float_t value) { min_duration = TemporalBound::tighter_lower(min_duration, TemporalBound { value, true }); });
    for (const auto each : upper)
        bound(each,
              formalism::BooleanOperatorKind::Le,
              [&](ygg::float_t value) { max_duration = TemporalBound::tighter_upper(max_duration, TemporalBound { value, false }); });
    for (const auto each : strict_upper)
        bound(each,
              formalism::BooleanOperatorKind::Lt,
              [&](ygg::float_t value) { max_duration = TemporalBound::tighter_upper(max_duration, TemporalBound { value, true }); });
    return { min_duration, max_duration };
}

/// The value bounds fix a duration at: equal, neither strict.
inline std::optional<ygg::float_t> fixed_by(TemporalBound min_duration, TemporalBound max_duration)
{
    if (!min_duration.strict && !max_duration.strict && min_duration.value == max_duration.value)
        return min_duration.value;
    return std::nullopt;
}

/// The value of a ground expression in `state`: through its symbolic scope where it has one, a number otherwise.
template<TaskKind Kind>
SymbolicTerm term_of(formalism::FunctionExpressionView<GroundTag> expression, const StateContext<Kind>& state)
{
    if (state.symbolic() != nullptr)
        return evaluate_symbolic(expression, state);
    return SymbolicTerm { true, evaluate(expression, state), 0 };
}

/// The next timed initial literals of a task after `progress` of them happened: those of the earliest time not yet
/// reached (the task lists them by time), as [progress, end).
template<typename TimedLiterals>
std::pair<std::uint32_t, std::uint32_t> next_timed_literals(TimedLiterals timed_literals, std::uint32_t progress)
{
    auto end = progress;
    while (end < timed_literals.size() && timed_literals[end].time() == timed_literals[progress].time())
        ++end;
    return { progress, end };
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
/// with (separated by epsilon), a duration (an end) or a fixed time (a timed initial literal), then the roles updated,
/// the network projected onto the origin, the open actions' starts and the roles' timepoints, and renumbered canonically.
/// Pooled scratch.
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
        TemporalBound max_duration = TemporalNetwork::unbounded;
        /// TIMED_LITERAL: its time, and how many timed initial literals happen at it.
        ygg::float_t time = 0;
        std::uint32_t timed_literals = 0;
        /// END: the bounds its duration constraints timed at the end give (evaluated now).
        TemporalBound end_min_duration = TemporalBound { 0, false };
        TemporalBound end_max_duration = TemporalNetwork::unbounded;
        /// START: the timed effects its start part enabled (each its effect and the range of `enabled_objects` its objects
        /// are; its start is the new timepoint).
        std::span<const EnabledEffect> enabled {};
        std::span<const std::uint32_t> enabled_objects {};
    };

    /// Adds `happening` to `parts`: false if the network becomes inconsistent (the happening cannot be scheduled).
    /// The total-time of `accumulators` (the successor's) becomes the latest earliest time of a happening so far (it is
    /// the parent's on entry), a strict one epsilon inside its bound (TemporalNetwork::earliest_time). Once the open
    /// actions are updated, `monitor(parts)` commits what their over-all conditions require of the new state and
    /// disables the timed effects whose over-all part fails (false: an over-all condition fails); then the constraints
    /// over at most one duration fold into the network, the part of total-cost the durations fixed since make a number
    /// moves into its accumulator, and what the state no longer reads goes.
    template<typename Monitor>
    [[nodiscard]] bool add(TemporalParts& parts, const Happening& happening, const Kind& kind, Accumulators& accumulators, Monitor monitor)
    {
        auto& makespan = accumulators.total_time;
        auto& network = parts.network;
        const auto now = static_cast<std::uint32_t>(network.add_timepoint());
        const auto contains = [](const auto& values, std::uint32_t value) { return std::ranges::find(values, value) != values.end(); };
        const auto reads_every = contains(happening.reads, every_variable);
        const auto writes_any = !happening.writes.empty();

        // Ordered after every frontier timepoint it interferes with.
        for (const auto& role : parts.roles)
        {
            auto interferes = false;
            switch (role.kind)
            {
                case TemporalRoleKind::WRITER:
                    interferes = reads_every || contains(happening.reads, role.variable) || contains(happening.writes, role.variable);
                    break;
                case TemporalRoleKind::READER:
                case TemporalRoleKind::OVER_ALL:
                    interferes = role.variable == every_variable ? writes_any : contains(happening.writes, role.variable);
                    break;
                case TemporalRoleKind::NUMERIC_WRITER:
                    interferes = contains(happening.numeric_reads, role.variable) || contains(happening.numeric_writes, role.variable);
                    break;
                case TemporalRoleKind::NUMERIC_READER:
                    interferes = contains(happening.numeric_writes, role.variable);
                    break;
                case TemporalRoleKind::LATEST:
                case TemporalRoleKind::ANCHOR:
                    break;
            }
            if (interferes && !network.constrain(now, role.timepoint, TemporalBound { -TemporalNetwork::epsilon, false }))
                return false;
            // An over-all condition holds from its start on (an open interval): it may start as its supporter writes.
            auto supports = false;
            if (role.kind == TemporalRoleKind::WRITER)
                supports = contains(happening.over_all, every_variable) || contains(happening.over_all, role.variable);
            else if (role.kind == TemporalRoleKind::NUMERIC_WRITER)
                supports = contains(happening.numeric_over_all, role.variable);
            if (supports && !network.constrain(now, role.timepoint, TemporalBound { 0, false }))
                return false;
        }
        // The states follow in time: the happening is after the latest one (the origin before any), or at its time (then
        // the state before it is no state of the trajectory: PDDL 3 reads one state per time).
        if (m_ordered)
        {
            auto latest = std::uint32_t { 0 };
            for (const auto& role : parts.roles)
                if (role.kind == TemporalRoleKind::LATEST)
                    latest = role.timepoint;
            const auto follows = m_simultaneous ? network.constrain_between(latest, now, TemporalBound { 0, false }, TemporalBound { 0, false }) :
                                                  network.constrain(now, latest, TemporalBound { 0, true });
            if (!follows)
                return false;
        }
        if (kind.kind == TransitionKind::END)
        {
            const auto& open = parts.open[kind.open];
            if (!network.constrain_between(open.start,
                                           now,
                                           TemporalBound::tighter_lower(open.min_duration, kind.end_min_duration),
                                           TemporalBound::tighter_upper(open.max_duration, kind.end_max_duration)))
                return false;
        }
        if (kind.kind == TransitionKind::TIMED_LITERAL
            && !network.constrain_between(0, now, TemporalBound { kind.time, false }, TemporalBound { kind.time, false }))
            return false;

        update_roles(parts, happening, kind, now);
        if (!monitor(parts) || !fold_symbolic_constraints(parts))
            return false;
        settle_auxiliary_values(parts, accumulators.total_cost);

        for (std::size_t t = 0; t < network.size(); ++t)
            makespan = std::max(makespan, network.earliest_time(t));

        if (m_recorder != nullptr)
            m_recorder->record(parts);
        project(parts);
        return true;
    }

    /// Records each happening it adds into `recorder` (none: nothing recorded), a plan's replay to schedule it.
    void set_recorder(ScheduleRecorder* recorder) noexcept { m_recorder = recorder; }

    /// Whether the states follow in time (a task with formulas over the state trajectory): each happening at the latest
    /// one or after it, the latest kept on the frontier (a LATEST role).
    void set_ordered(bool ordered) noexcept { m_ordered = ordered; }

    /// Whether the next happening it adds is at the time of the latest one (else after it), where the states follow in
    /// time.
    void set_simultaneous(bool simultaneous) noexcept { m_simultaneous = simultaneous; }

private:
    /// The writers and readers of what the happening writes are replaced by it; it reads what it reads; a start protects
    /// its over-all variables and opens its action; an end releases its action's protection (its over-all variables it
    /// reads, as listed in `happening.reads`) and closes it.
    void update_roles(TemporalParts& parts, const Happening& happening, const Kind& kind, std::uint32_t now) const
    {
        const auto contains = [](const auto& values, std::uint32_t value) { return std::ranges::find(values, value) != values.end(); };
        auto& roles = parts.roles;
        const auto removed = std::ranges::remove_if(roles,
                                                    [&](const TemporalRole& role)
                                                    {
                                                        switch (role.kind)
                                                        {
                                                            case TemporalRoleKind::WRITER:
                                                            case TemporalRoleKind::READER:
                                                                return contains(happening.writes, role.variable);
                                                            case TemporalRoleKind::NUMERIC_WRITER:
                                                            case TemporalRoleKind::NUMERIC_READER:
                                                                return contains(happening.numeric_writes, role.variable);
                                                            case TemporalRoleKind::OVER_ALL:
                                                                return kind.kind == TransitionKind::END && role.timepoint == parts.open[kind.open].start;
                                                            case TemporalRoleKind::LATEST:
                                                                return true;
                                                            case TemporalRoleKind::ANCHOR:
                                                                return false;
                                                        }
                                                        return false;
                                                    });
        roles.erase(removed.begin(), removed.end());
        if (m_ordered)
            roles.push_back(TemporalRole { TemporalRoleKind::LATEST, 0, now });
        for (const auto variable : happening.writes)
            roles.push_back(TemporalRole { TemporalRoleKind::WRITER, variable, now });
        for (const auto variable : happening.reads)
            if (!contains(happening.writes, variable))
                roles.push_back(TemporalRole { TemporalRoleKind::READER, variable, now });
        for (const auto term : happening.numeric_writes)
            roles.push_back(TemporalRole { TemporalRoleKind::NUMERIC_WRITER, term, now });
        for (const auto term : happening.numeric_reads)
            if (!contains(happening.numeric_writes, term))
                roles.push_back(TemporalRole { TemporalRoleKind::NUMERIC_READER, term, now });

        if (kind.kind == TransitionKind::START)
        {
            for (const auto variable : happening.over_all)
                roles.push_back(TemporalRole { TemporalRoleKind::OVER_ALL, variable, now });
            // Numeric over-all conditions: protected as readers until the end reads them again.
            for (const auto term : happening.numeric_over_all)
                roles.push_back(TemporalRole { TemporalRoleKind::NUMERIC_READER, term, now });
            const auto duration = static_cast<std::uint32_t>(parts.durations.size());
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
        else if (kind.kind == TransitionKind::END)
        {
            const auto& open = parts.open[kind.open];
            parts.durations[open.duration].end = now;
            const auto start = open.start;
            const auto ended = std::ranges::remove_if(parts.enabled, [&](const EnabledEffect& enabled) { return enabled.start == start; });
            parts.enabled.erase(ended.begin(), ended.end());
            parts.open.erase(parts.open.begin() + static_cast<std::ptrdiff_t>(kind.open));
        }
        else if (kind.kind == TransitionKind::TIMED_LITERAL)
        {
            parts.til_progress += kind.timed_literals;
        }
    }

    /// Keeps the origin, the open actions' starts and the roles' timepoints, numbered in a canonical order: the open
    /// actions by (action, bounds, start's window), then the roles by (kind, variable, timepoint's window).
    void project(TemporalParts& parts)
    {
        const auto& network = parts.network;
        const auto window = [&](std::uint32_t t) { return std::pair(network.earliest(t), network.latest(t)); };
        std::ranges::sort(parts.open,
                          [&](const OpenAction& a, const OpenAction& b)
                          {
                              return std::tuple(a.action, a.min_duration, a.max_duration, window(a.start))
                                     < std::tuple(b.action, b.min_duration, b.max_duration, window(b.start));
                          });
        std::ranges::sort(parts.roles,
                          [&](const TemporalRole& a, const TemporalRole& b)
                          { return std::tuple(a.kind, a.variable, window(a.timepoint)) < std::tuple(b.kind, b.variable, window(b.timepoint)); });

        m_renumbered.assign(network.size(), unassigned);
        m_kept.clear();
        const auto keep = [&](std::uint32_t t)
        {
            if (m_renumbered[t] == unassigned)
            {
                m_renumbered[t] = static_cast<std::uint32_t>(m_kept.size());
                m_kept.push_back(t);
            }
            return m_renumbered[t];
        };
        compact_symbolic(parts);
        static_cast<void>(keep(0));
        for (auto& open : parts.open)
            open.start = keep(open.start);
        for (auto& role : parts.roles)
            role.timepoint = keep(role.timepoint);
        for (auto& duration : parts.durations)
        {
            duration.start = keep(duration.start);
            if (duration.end != open_end)
                duration.end = keep(duration.end);
        }
        for (auto& enabled : parts.enabled)
            enabled.start = keep(enabled.start);
        parts.network.project(m_kept);
        if (m_recorder != nullptr)
            m_recorder->project(std::span<const std::size_t>(m_kept));

        std::ranges::sort(parts.roles);
        parts.roles.erase(std::ranges::unique(parts.roles).begin(), parts.roles.end());
        sort_enabled(parts);
    }

    /// Keeps the durations the open actions and the symbolic values and constraints read, and the expression nodes these
    /// read (each distinct node once), numbered in the order they are first read: the open actions' durations, then the
    /// values (by function term), the auxiliary values, then the constraints (each distinct one once).
    void compact_symbolic(TemporalParts& parts)
    {
        m_duration_map.assign(parts.durations.size(), unassigned);
        m_durations.clear();
        for (auto& open : parts.open)
            open.duration = keep_duration(parts, open.duration);

        m_node_map.assign(parts.nodes.size(), unassigned);
        m_nodes.clear();
        for (auto& value : parts.values)
            value.node = copy_node(parts, value.node);
        for (auto& value : parts.auxiliary_values)
            value.node = copy_node(parts, value.node);
        auto kept = std::size_t { 0 };
        for (std::size_t i = 0; i < parts.constraints.size(); ++i)
        {
            auto constraint = parts.constraints[i];
            constraint.left = copy_node(parts, constraint.left);
            constraint.right = copy_node(parts, constraint.right);
            const auto earlier = std::span<const SymbolicConstraint>(parts.constraints).first(kept);
            if (std::ranges::find(earlier, constraint) == earlier.end())
                parts.constraints[kept++] = constraint;
        }
        parts.constraints.resize(kept);
        parts.nodes.clear();
        for (const auto& node : m_nodes)
            parts.nodes.push_back(node);
        parts.durations.clear();
        for (const auto& duration : m_durations)
            parts.durations.push_back(duration);
    }

    static constexpr std::uint32_t unassigned = std::numeric_limits<std::uint32_t>::max();

    /// The new position of a duration the state keeps (compact_symbolic).
    std::uint32_t keep_duration(const TemporalParts& parts, std::uint32_t duration)
    {
        if (m_duration_map[duration] == unassigned)
        {
            m_duration_map[duration] = static_cast<std::uint32_t>(m_durations.size());
            m_durations.push_back(parts.durations[duration]);
        }
        return m_duration_map[duration];
    }

    /// The new position of a node the state keeps, its operands first (compact_symbolic): an equal node kept already.
    std::uint32_t copy_node(const TemporalParts& parts, std::uint32_t index)
    {
        if (m_node_map[index] != unassigned)
            return m_node_map[index];
        auto node = parts.nodes[index];
        if (node.kind == SymbolicKind::DURATION)
        {
            node.left = keep_duration(parts, node.left);
        }
        else if (node.kind != SymbolicKind::CONSTANT)
        {
            node.left = copy_node(parts, node.left);
            node.right = copy_node(parts, node.right);
        }
        const auto same = std::ranges::find(m_nodes, node);
        const auto copied = static_cast<std::uint32_t>(same - m_nodes.begin());
        if (same == m_nodes.end())
            m_nodes.push_back(node);
        m_node_map[index] = copied;
        return copied;
    }

    /// Orders the enabled effects by (start, effect, objects), their objects laid out in that order.
    void sort_enabled(TemporalParts& parts)
    {
        const auto objects = [&](const EnabledEffect& enabled)
        { return std::span<const std::uint32_t>(parts.enabled_objects).subspan(enabled.first, enabled.count); };
        std::ranges::sort(parts.enabled,
                          [&](const EnabledEffect& a, const EnabledEffect& b)
                          {
                              if (a.start != b.start || a.effect != b.effect)
                                  return std::pair(a.start, a.effect) < std::pair(b.start, b.effect);
                              return std::ranges::lexicographical_compare(objects(a), objects(b));
                          });
        m_objects.clear();
        for (auto& enabled : parts.enabled)
        {
            const auto first = static_cast<std::uint32_t>(m_objects.size());
            for (const auto object : objects(enabled))
                m_objects.push_back(object);
            enabled.first = first;
        }
        parts.enabled_objects.clear();
        for (const auto object : m_objects)
            parts.enabled_objects.push_back(object);
    }

    urd::Store<urd::sequence<std::uint32_t>> m_renumbered;
    urd::Store<urd::sequence<std::size_t>> m_kept;
    urd::Store<urd::sequence<std::uint32_t>> m_duration_map;
    urd::Store<urd::sequence<DurationVariable>> m_durations;
    urd::Store<urd::sequence<std::uint32_t>> m_node_map;
    urd::Store<urd::sequence<SymbolicNode>> m_nodes;
    urd::Store<urd::sequence<std::uint32_t>> m_objects;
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
                       TemporalStepper* stepper)
{
    if (program.empty())
        return true;
    if (program.has_monitors())
    {
        auto simultaneous = false;
        if (stepper != nullptr)
        {
            constexpr auto none = std::numeric_limits<std::uint32_t>::max();
            simultaneous = cases.decide(none, none, 0, false);
            stepper->set_simultaneous(simultaneous);
        }
        if (!simultaneous
            && !step_monitors(parent,
                              state.monitor_storage.parts,
                              program,
                              MonitorTime { stepper != nullptr ? &state.temporal_storage.parts : nullptr, &cases }))
            return false;
    }
    if (kind == TransitionKind::TIMED_LITERAL)
        return true;
    auto objects = program.builders().buffer<std::vector<std::uint32_t>>();
    if (const auto action = binding(*objects); action.has_value())
        count_preference_violations(parent,
                                    kind == TransitionKind::END ? action->end_preferences() : action->preferences(),
                                    *objects,
                                    state.monitor_storage.parts,
                                    program);
    return true;
}

/// The action a label's interned binding names, its objects (its parameters') written into `objects`.
template<TaskKind Kind>
std::optional<formalism::ActionView<LiftedTag>> label_action(const Task<Kind>& task, const urd::data<Transition>& label, std::vector<std::uint32_t>& objects)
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

/// The action of a binding (an action row's, or a lifted binding applied borrowed: its objects), its objects (its
/// parameters') written into `objects`.
template<std::ranges::sized_range Objects>
std::optional<formalism::ActionView<LiftedTag>>
borrowed_action(formalism::ActionView<LiftedTag> action, const Objects& binding, std::vector<std::uint32_t>& objects)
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
    const auto progress = state_context.temporal_storage().parts().til_progress;
    if (progress >= timed_literals.size())
    {
        start_successor(out, node.context(), label);
        return;
    }
    const auto [begin, end] = next_timed_literals(timed_literals, progress);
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
                                                                                      std::span<const formalism::OutcomeView<GroundTag>> {},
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
                                              [](std::vector<std::uint32_t>&) { return std::optional<formalism::ActionView<LiftedTag>>(); },
                                              *evaluator.monitors,
                                              evaluator.cases,
                                              &evaluator.stepper)
                                          && evaluator.stepper.add(state.temporal_storage.parts,
                                                                   happening,
                                                                   temporal,
                                                                   accumulators,
                                                                   [&](TemporalParts& parts) { return monitor(state, parts); });
                    return accumulators;
                },
                outcome,
                [&evaluator] { return evaluator.scheduled; });
        });
}

}

#endif
