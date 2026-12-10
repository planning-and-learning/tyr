// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_ASTAR_EAGER_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_ASTAR_EAGER_HPP_

#include "engine.hpp"
#include "parent_state.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/environments/deterministic/algorithms/astar_eager.hpp"
#include "tyr/planning/environments/deterministic/algorithms/astar_eager/event_handler.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <urd/repr/queues/queue.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning::detail
{

template<TaskKind Kind, SearchKind Search>
struct AStarModePolicy;

template<TaskKind Kind>
struct AStarModePolicy<Kind, SequentialSearch>
{
    static constexpr bool terminate_on_goal = true;
    static constexpr bool supports_priority_layer_synchronization = false;

    static constexpr bool should_discard(ygg::float_t, ygg::float_t) noexcept { return false; }

    template<typename EmitEvent, typename FinishPriorityLayer>
    static void finish_f_layer(ygg::float_t entry_f_value, ygg::float_t& current_f_value, EmitEvent&& emit_event, FinishPriorityLayer&& finish_priority_layer)
    {
        if (entry_f_value <= current_f_value)
            return;

        std::forward<EmitEvent>(emit_event)([&](auto& handler) { handler.on_finish_f_layer(current_f_value); });
        std::forward<FinishPriorityLayer>(finish_priority_layer)(current_f_value);
        current_f_value = entry_f_value;
    }

    static constexpr bool synchronize_priority_layers(const astar_eager::Options<Kind>&) noexcept { return false; }
};

template<TaskKind Kind>
struct AStarModePolicy<Kind, ParallelSearch>
{
    static constexpr bool terminate_on_goal = false;
    static constexpr bool supports_priority_layer_synchronization = true;

    static constexpr bool should_discard(ygg::float_t entry_f_value, ygg::float_t incumbent_cost) noexcept
    {
        // Work credits keep every open entry and in-flight state alive, so exhausting entries below the incumbent proves the global lower bound.
        return entry_f_value >= incumbent_cost;
    }

    template<typename EmitEvent, typename FinishPriorityLayer>
    static constexpr void finish_f_layer(ygg::float_t, ygg::float_t&, EmitEvent&&, FinishPriorityLayer&&) noexcept
    {
    }

    static bool synchronize_priority_layers(const astar_eager::Options<Kind>& options) noexcept
    { return options.parallel_search_mode == astar_eager::ParallelSearchMode::SYNCHRONOUS; }
};

template<TaskKind Kind, SearchKind Search>
class EagerAStarPolicy
{
public:
    using ModePolicy = AStarModePolicy<Kind, Search>;
    using ParentPolicy = ParentStatePolicy<Kind, Search>;
    using SearchTag = Search;
    using Options = astar_eager::Options<Kind>;
    using EventHandlerPtr = astar_eager::EventHandlerPtr<Kind>;
    using WorkerEventHandlerPtr = astar_eager::WorkerEventHandlerPtr<Kind>;
    using ParentState = typename ParentPolicy::Type;
    static constexpr bool terminate_on_goal = ModePolicy::terminate_on_goal;
    /// Whether it orders nodes by the metric (orders nodes by f = g + h, g the metric): what require_search_metric checks a task's metric for.
    static constexpr bool orders_by_metric = true;
    static constexpr bool supports_priority_layer_synchronization = ModePolicy::supports_priority_layer_synchronization;
    static constexpr bool emits_priority_layer_events = true;

    struct SearchNode
    {
        ygg::float_t g_value {};
        ygg::float_t h_value {};
        ParentState parent_state;
        SearchNodeStatus status {};
        /// What its path accumulated (total-cost, total-time): what its successors continue.
        Accumulators accumulators;
    };

    struct SuccessorMetadata
    {
        WorkerStateIndex<Kind> parent;
        ygg::float_t source_g_value;
    };

    struct QueueEntry
    {
        using KeyType = std::tuple<ygg::float_t, SearchNodeStatus, ygg::uint_t>;

        ygg::float_t f_value {};
        urd::index<State<Kind>> state {};
        SearchNodeStatus status {};
        ygg::uint_t step {};

        [[nodiscard]] KeyType key() const { return std::make_tuple(f_value, status, step); }
    };

    struct PoppedEntry
    {
        ygg::float_t f_value;
        urd::index<State<Kind>> state;
    };

    EagerAStarPolicy(Heuristic<Kind>&, const Options&) {}

    SearchNode& initialize_start(urd::index<State<Kind>> state, ygg::float_t g_value, ygg::float_t h_value)
    {
        m_f_value = ygg::FloatTolerance<ygg::float_t>::canonicalize(g_value + h_value);
        if (std::isnan(m_f_value))
            throw std::runtime_error("A* start f-value is NaN.");
        auto& start = search_node(state);
        start.status = h_value == std::numeric_limits<ygg::float_t>::infinity() ? SearchNodeStatus::DEAD_END : SearchNodeStatus::OPEN;
        start.g_value = g_value;
        start.h_value = h_value;
        return start;
    }

    [[nodiscard]] ygg::float_t start_priority() const noexcept { return m_f_value; }

    void open_start(urd::index<State<Kind>> state, const SearchNode& search_node)
    { m_openlist.push(QueueEntry { m_f_value, state, search_node.status, m_step++ }); }

    [[nodiscard]] bool empty() const { return m_openlist.empty(); }

    [[nodiscard]] ygg::float_t min_priority() const noexcept
    { return m_openlist.empty() ? std::numeric_limits<ygg::float_t>::infinity() : m_openlist.top().f_value; }

    [[nodiscard]] size_t num_open_entries() const noexcept { return m_openlist.size(); }

    PoppedEntry pop()
    {
        const auto entry = m_openlist.top();
        m_openlist.pop();
        return PoppedEntry { entry.f_value, entry.state };
    }

    [[nodiscard]] bool should_discard(const PoppedEntry& entry, ygg::float_t incumbent_cost) const noexcept
    { return ModePolicy::should_discard(entry.f_value, incumbent_cost); }

    SearchNode& search_node(urd::index<State<Kind>> state)
    {
        static const auto default_node = SearchNode { std::numeric_limits<ygg::float_t>::infinity(),
                                                      std::numeric_limits<ygg::float_t>::quiet_NaN(),
                                                      ParentPolicy::no_parent(),
                                                      SearchNodeStatus::NEW,
                                                      Accumulators {} };
        return detail::search_node(state, m_search_nodes, default_node);
    }

    template<typename EvaluateUnlocked, typename ImproveBestH, typename EmitEvent, typename FinishPriorityLayer>
    ExpansionResult prepare_expansion(const PoppedEntry& entry,
                                      const NodeBuilderView<Kind>& node,
                                      SearchNode& search_node,
                                      Statistics& statistics,
                                      EvaluateUnlocked&&,
                                      ImproveBestH&&,
                                      EmitEvent&& emit_event,
                                      FinishPriorityLayer&& finish_priority_layer)
    {
        ModePolicy::finish_f_layer(entry.f_value, m_f_value, emit_event, std::forward<FinishPriorityLayer>(finish_priority_layer));
        // A remote lower-f entry may arrive later, so a parallel worker cannot declare an f-layer finished.

        if (search_node.status == SearchNodeStatus::GOAL)
            return ExpansionResult::GOAL;

        statistics.increment_num_expanded();
        std::forward<EmitEvent>(emit_event)([&](auto& handler) { handler.on_expand_node(node); });
        search_node.status = SearchNodeStatus::CLOSED;
        return ExpansionResult::EXPAND;
    }

    [[nodiscard]] SuccessorMetadata
    make_successor_metadata(urd::index<Worker> worker, const NodeBuilderView<Kind>& node, const TransitionLabel<Kind>&, formalism::Builder&) const
    { return SuccessorMetadata { WorkerStateIndex<Kind> { worker, node.state().index() }, node.metric() }; }

    void open_successor(urd::index<State<Kind>> state, ygg::float_t g_value, ygg::float_t h_value, SearchNodeStatus status, bool)
    {
        const auto f_value = ygg::FloatTolerance<ygg::float_t>::canonicalize(g_value + h_value);
        if (std::isnan(f_value))
            throw std::runtime_error("A* successor f-value is NaN.");
        m_openlist.push(QueueEntry { f_value, state, status, m_step++ });
    }

    template<typename Engine, typename WorkerData, typename EvaluateHeuristic, typename EmitTransition>
    AcceptanceResult accept_successor(Engine& engine,
                                      WorkerData& worker,
                                      const NodeBuilderView<Kind>& source_node,
                                      const NodeBuilderView<Kind>& successor_node,
                                      const RoutedSuccessorT<Engine>& routed_successor,
                                      SearchNode& successor_search_node,
                                      bool is_new,
                                      EvaluateHeuristic&& evaluate_heuristic,
                                      EmitTransition emit_transition)
    {
        const auto source_state = source_node.state().unpack();
        const auto successor_state = successor_node.state().unpack();
        const auto g_value = successor_node.metric();

        // Optimal only where no step lowers the metric (no negative step cost).
        if (g_value < source_node.metric())
            throw std::invalid_argument("AStarEager::find_solution(...): a transition lowers the task's metric, so A* would not find an optimal plan.");

        if (g_value >= successor_search_node.g_value)
        {
            emit_transition(TransitionOutcome::DUPLICATE);
            return AcceptanceResult::DISCARDED;
        }

        if (engine.m_execution.is_generated_goal(engine, worker, routed_successor, successor_state))
        {
            worker.statistics.increment_num_generated_successors();
            successor_search_node.parent_state = ParentPolicy::make_parent(routed_successor.metadata.parent);
            successor_search_node.g_value = g_value;
            successor_search_node.accumulators = successor_node.accumulators();
            successor_search_node.h_value = 0;

            if (auto result = engine.m_execution
                                  .accept_generated_goal(engine, worker, successor_search_node, routed_successor, successor_state, g_value, emit_transition))
                return *result;

            successor_search_node.status = SearchNodeStatus::GOAL;
            open_successor(successor_state.pack().index(), g_value, 0, successor_search_node.status, false);
            emit_transition(TransitionOutcome::GOAL);
            return AcceptanceResult::QUEUED;
        }

        if (worker.pruning_strategy->should_prune_successor_state(source_state, successor_state, is_new))
        {
            if (is_new)
                successor_search_node.status = SearchNodeStatus::CLOSED;
            worker.statistics.increment_num_pruned();
            emit_transition(TransitionOutcome::PRUNED);
            return AcceptanceResult::DISCARDED;
        }

        worker.statistics.increment_num_generated_successors();
        successor_search_node.parent_state = ParentPolicy::make_parent(routed_successor.metadata.parent);
        successor_search_node.g_value = g_value;
        successor_search_node.accumulators = successor_node.accumulators();

        if (successor_search_node.status == SearchNodeStatus::HEURISTIC_PENDING)
        {
            emit_transition(TransitionOutcome::RELAXED);
            return AcceptanceResult::DISCARDED;
        }

        auto h_value = successor_search_node.h_value;
        if (std::isnan(h_value))
        {
            successor_search_node.status = SearchNodeStatus::HEURISTIC_PENDING;
            h_value = ygg::FloatTolerance<ygg::float_t>::canonicalize(std::forward<EvaluateHeuristic>(evaluate_heuristic)(successor_state));
        }
        if (std::isnan(h_value))
            throw std::runtime_error("find_solution(...): successor heuristic value is NaN.");
        if (!engine.m_execution.running())
            return AcceptanceResult::TERMINAL;

        auto& accepted_search_node = worker.search_node(successor_state.pack().index());
        accepted_search_node.h_value = h_value;
        if (h_value == std::numeric_limits<ygg::float_t>::infinity())
        {
            if (accepted_search_node.status != SearchNodeStatus::DEAD_END)
                worker.statistics.increment_num_deadends();
            accepted_search_node.status = SearchNodeStatus::DEAD_END;
            emit_transition(TransitionOutcome::DEAD_END);
            return AcceptanceResult::DISCARDED;
        }

        accepted_search_node.status = SearchNodeStatus::OPEN;
        open_successor(successor_state.pack().index(), accepted_search_node.g_value, h_value, accepted_search_node.status, false);

        emit_transition(is_new ? TransitionOutcome::OPENED : TransitionOutcome::RELAXED);
        return AcceptanceResult::QUEUED;
    }

    static bool synchronize_priority_layers(const Options& options) noexcept { return ModePolicy::synchronize_priority_layers(options); }

    template<typename Handler>
    static void on_start_search(Handler& handler, const NodeBuilderView<Kind>& node, ygg::float_t priority)
    { handler.on_start_search(node, priority); }

    template<typename Handler>
    static void on_finish_priority_layer(Handler& handler, ygg::float_t priority, const Statistics& statistics)
    { handler.on_finish_f_layer(priority, statistics); }

    [[nodiscard]] const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes() const noexcept { return m_search_nodes; }

private:
    ygg::uint_t m_step { 0 };
    ygg::float_t m_f_value { 0 };
    urd::Store<urd::sequence<SearchNode>, urd::stable_refs> m_search_nodes;
    urd::Store<urd::queue<QueueEntry>, urd::by_priority, urd::order_by<urd::by<&QueueEntry::key>>> m_openlist;
};

// Search nodes and queue entries are dense in hot loops; these sizes guard their layout.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers): the numbers are what these assertions check
static_assert(sizeof(EagerAStarPolicy<LiftedTag, SequentialSearch>::SearchNode) == 5 * sizeof(ygg::float_t));
static_assert(sizeof(EagerAStarPolicy<GroundTag, SequentialSearch>::SearchNode) == 5 * sizeof(ygg::float_t));
static_assert(sizeof(EagerAStarPolicy<LiftedTag, ParallelSearch>::SearchNode) == 6 * sizeof(ygg::float_t));
static_assert(sizeof(EagerAStarPolicy<GroundTag, ParallelSearch>::SearchNode) == 6 * sizeof(ygg::float_t));
static_assert(sizeof(EagerAStarPolicy<LiftedTag, SequentialSearch>::QueueEntry) == 3 * sizeof(ygg::float_t));
static_assert(sizeof(EagerAStarPolicy<GroundTag, SequentialSearch>::QueueEntry) == 3 * sizeof(ygg::float_t));
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers)

}

#endif
