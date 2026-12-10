// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_BRFS_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_BRFS_HPP_

#include "engine.hpp"
#include "parent_state.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/environments/deterministic/algorithms/brfs.hpp"
#include "tyr/planning/environments/deterministic/algorithms/brfs/event_handler.hpp"

#include <cstddef>
#include <limits>
#include <urd/repr/queues/queue.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning::detail
{

template<SearchKind Search>
struct BreadthFirstModePolicy;

template<>
struct BreadthFirstModePolicy<SequentialSearch>
{
    static constexpr bool supports_priority_layer_synchronization = false;

    template<typename FinishPriorityLayer>
    static void finish_layer(ygg::uint_t depth, ygg::uint_t& current_layer, FinishPriorityLayer&& finish_priority_layer)
    {
        if (depth <= current_layer)
            return;

        std::forward<FinishPriorityLayer>(finish_priority_layer)(static_cast<ygg::float_t>(current_layer));
        current_layer = depth;
    }

    template<TaskKind Kind>
    static constexpr bool synchronize_priority_layers(const brfs::Options<Kind>&) noexcept
    { return false; }
};

template<>
struct BreadthFirstModePolicy<ParallelSearch>
{
    static constexpr bool supports_priority_layer_synchronization = true;

    template<typename FinishPriorityLayer>
    static constexpr void finish_layer(ygg::uint_t, ygg::uint_t&, FinishPriorityLayer&&) noexcept
    {
    }

    template<TaskKind Kind>
    static constexpr bool synchronize_priority_layers(const brfs::Options<Kind>&) noexcept
    { return true; }
};

template<TaskKind Kind, SearchKind Search>
class BreadthFirstPolicy
{
public:
    using ModePolicy = BreadthFirstModePolicy<Search>;
    using ParentPolicy = ParentStatePolicy<Kind, Search>;
    using SearchTag = Search;
    using Options = brfs::Options<Kind>;
    using EventHandlerPtr = brfs::EventHandlerPtr<Kind>;
    using WorkerEventHandlerPtr = brfs::WorkerEventHandlerPtr<Kind>;
    using ParentState = typename ParentPolicy::Type;

    static constexpr bool terminate_on_goal = true;
    /// Whether it orders nodes by the metric (orders nodes by depth: the metric unread): what require_search_metric checks a task's metric for.
    static constexpr bool orders_by_metric = false;
    static constexpr bool supports_priority_layer_synchronization = ModePolicy::supports_priority_layer_synchronization;
    static constexpr bool emits_priority_layer_events = true;

    struct SearchNode
    {
        ygg::uint_t g_value {};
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

    struct PoppedEntry
    {
        ygg::uint_t depth;
        urd::index<State<Kind>> state;
    };

    BreadthFirstPolicy(Heuristic<Kind>&, const Options&) {}

    SearchNode& initialize_start(urd::index<State<Kind>> state, ygg::float_t, ygg::float_t)
    {
        auto& start = search_node(state);
        start.g_value = 0;
        start.status = SearchNodeStatus::OPEN;
        return start;
    }

    static constexpr ygg::float_t start_priority() noexcept { return 0; }

    void open_start(urd::index<State<Kind>> state, const SearchNode& search_node) { m_openlist.push(PoppedEntry { search_node.g_value, state }); }

    [[nodiscard]] bool empty() const noexcept { return m_openlist.empty(); }

    [[nodiscard]] ygg::float_t min_priority() const noexcept
    { return m_openlist.empty() ? std::numeric_limits<ygg::float_t>::infinity() : static_cast<ygg::float_t>(m_openlist.front().depth); }

    [[nodiscard]] size_t num_open_entries() const noexcept { return m_openlist.size(); }

    PoppedEntry pop()
    {
        const auto entry = m_openlist.front();
        m_openlist.pop();
        return entry;
    }

    static constexpr bool should_discard(const PoppedEntry&, ygg::float_t) noexcept { return false; }

    SearchNode& search_node(urd::index<State<Kind>> state)
    {
        static const auto default_node =
            SearchNode { std::numeric_limits<ygg::uint_t>::max(), ParentPolicy::no_parent(), SearchNodeStatus::NEW, Accumulators {} };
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
        ModePolicy::finish_layer(entry.depth, m_current_layer, std::forward<FinishPriorityLayer>(finish_priority_layer));
        statistics.increment_num_expanded();
        std::forward<EmitEvent>(emit_event)([&](auto& handler) { handler.on_expand_node(node); });
        search_node.status = SearchNodeStatus::CLOSED;
        return ExpansionResult::EXPAND;
    }

    static SuccessorMetadata
    make_successor_metadata(urd::index<Worker> worker, const NodeBuilderView<Kind>& node, const TransitionLabel<Kind>&, formalism::Builder&)
    { return SuccessorMetadata { WorkerStateIndex<Kind> { worker, node.state().index() }, node.metric() }; }

    void open_successor(urd::index<State<Kind>> state, ygg::float_t g_value, ygg::float_t, SearchNodeStatus, bool)
    { m_openlist.push(PoppedEntry { static_cast<ygg::uint_t>(g_value), state }); }

    template<typename Engine, typename WorkerData, typename EvaluateHeuristic, typename EmitTransition>
    AcceptanceResult accept_successor(Engine& engine,
                                      WorkerData& worker,
                                      const NodeBuilderView<Kind>& source_node,
                                      const NodeBuilderView<Kind>& successor_node,
                                      const RoutedSuccessorT<Engine>& routed_successor,
                                      SearchNode& successor_search_node,
                                      bool is_new,
                                      EvaluateHeuristic&&,
                                      EmitTransition emit_transition)
    {
        if (!is_new)
        {
            emit_transition(TransitionOutcome::DUPLICATE);
            return AcceptanceResult::DISCARDED;
        }

        const auto source_state = source_node.state().unpack();
        const auto successor_state = successor_node.state().unpack();
        const auto g_value = successor_node.metric();
        successor_search_node.status = SearchNodeStatus::OPEN;
        successor_search_node.g_value = static_cast<ygg::uint_t>(g_value);
        successor_search_node.accumulators = successor_node.accumulators();
        successor_search_node.parent_state = ParentPolicy::make_parent(routed_successor.metadata.parent);

        const auto is_goal = engine.m_execution.is_generated_goal(engine, worker, routed_successor, successor_state);
        if (!is_goal && worker.pruning_strategy->should_prune_successor_state(source_state, successor_state, true))
        {
            successor_search_node.status = SearchNodeStatus::CLOSED;
            worker.statistics.increment_num_pruned();
            emit_transition(TransitionOutcome::PRUNED);
            return AcceptanceResult::DISCARDED;
        }

        worker.statistics.increment_num_generated_successors();
        if (is_goal)
        {
            successor_search_node.status = SearchNodeStatus::GOAL;
            emit_transition(TransitionOutcome::GOAL);
            engine.solve(worker, successor_node);
            return AcceptanceResult::TERMINAL;
        }

        open_successor(successor_state.pack().index(), g_value, 0, SearchNodeStatus::OPEN, false);
        emit_transition(TransitionOutcome::OPENED);
        return AcceptanceResult::QUEUED;
    }

    static constexpr bool synchronize_priority_layers(const Options& options) noexcept { return ModePolicy::synchronize_priority_layers(options); }

    template<typename Handler>
    static void on_start_search(Handler& handler, const NodeBuilderView<Kind>& node, ygg::float_t)
    { handler.on_start_search(node); }

    template<typename Handler>
    static void on_finish_priority_layer(Handler& handler, ygg::float_t priority, const Statistics& statistics)
    { handler.on_finish_layer(static_cast<ygg::uint_t>(priority), statistics); }

    [[nodiscard]] const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes() const noexcept { return m_search_nodes; }

private:
    ygg::uint_t m_current_layer { 0 };
    urd::Store<urd::sequence<SearchNode>, urd::stable_refs> m_search_nodes;
    urd::Store<urd::queue<PoppedEntry>, urd::fifo> m_openlist;
};

// Search nodes are dense in hot loops; these sizes guard their layout.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers): the numbers are what these assertions check
static_assert(sizeof(BreadthFirstPolicy<LiftedTag, SequentialSearch>::SearchNode) == 8 * sizeof(ygg::uint_t));
static_assert(sizeof(BreadthFirstPolicy<GroundTag, SequentialSearch>::SearchNode) == 8 * sizeof(ygg::uint_t));
static_assert(sizeof(BreadthFirstPolicy<LiftedTag, ParallelSearch>::SearchNode) == 8 * sizeof(ygg::uint_t));
static_assert(sizeof(BreadthFirstPolicy<GroundTag, ParallelSearch>::SearchNode) == 8 * sizeof(ygg::uint_t));
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers)

}

#endif
