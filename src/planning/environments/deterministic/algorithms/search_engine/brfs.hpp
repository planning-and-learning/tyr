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
    /// Whether it leaves a goal that reads derived atoms to the expansion of a state, which evaluates the axioms.
    static constexpr bool tests_derived_goals_on_expansion = false;
    /// Whether it orders nodes by the metric (orders nodes by depth: the metric unread): what require_search_metric checks a task's metric for.
    static constexpr bool orders_by_metric = false;
    static constexpr bool supports_priority_layer_synchronization = ModePolicy::supports_priority_layer_synchronization;
    static constexpr bool emits_priority_layer_events = true;

    struct SearchNode
    {
        ygg::uint_t g_value { std::numeric_limits<ygg::uint_t>::max() };
        ParentState parent_state { ParentPolicy::no_parent() };
        SearchNodeStatus status { SearchNodeStatus::NEW };
        /// What its path accumulated (total-cost, total-time): what its successors continue.
        Accumulators accumulators;
    };

    using SuccessorMetadata = ParentMetadata<Kind>;

    struct PoppedEntry
    {
        ygg::uint_t depth;
        urd::index<UnextendedState<Kind>> state;
    };

    BreadthFirstPolicy(Heuristic<Kind>&, const Options&) {}

    void initialize_start(SearchNode& start, ygg::float_t, ygg::float_t)
    {
        start.g_value = 0;
        start.status = SearchNodeStatus::OPEN;
    }

    static constexpr ygg::float_t start_priority() noexcept { return 0; }

    void open_start(urd::index<UnextendedState<Kind>> state, const SearchNode& search_node) { m_openlist.push(PoppedEntry { search_node.g_value, state }); }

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

    template<typename EvaluateUnlocked, typename ImproveBestH, typename EmitEvent, typename FinishPriorityLayer>
    ExpansionResult prepare_expansion(const PoppedEntry& entry,
                                      const UnextendedNodeBuilderView<Kind>& node,
                                      const ExtendedStateBuilderView<Kind>& /*state*/,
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
    make_successor_metadata(urd::index<Worker> worker, const UnextendedNodeBuilderView<Kind>& node, const TransitionLabel<Kind>&, formalism::Builder&)
    { return SuccessorMetadata { WorkerStateIndex<Kind> { worker, node.state().index() }, node.metric() }; }

    template<typename Engine, typename WorkerData, typename EvaluateHeuristic, typename EmitTransition>
    AcceptanceResult accept_successor(Engine& engine,
                                      WorkerData& worker,
                                      const DeliveryT<Engine>& delivery,
                                      const UnextendedNodeBuilderView<Kind>& successor_node,
                                      const StateDelta& delta,
                                      SearchNode& successor_search_node,
                                      bool is_new,
                                      EvaluateHeuristic&&,
                                      EmitTransition emit_transition)
    {
        return engine.accept_new_successor(worker,
                                           delivery,
                                           successor_node,
                                           delta,
                                           successor_search_node,
                                           is_new,
                                           emit_transition,
                                           [&](urd::index<UnextendedState<Kind>> state)
                                           { m_openlist.push(PoppedEntry { successor_search_node.g_value, state }); });
    }

    static constexpr bool synchronize_priority_layers(const Options& options) noexcept { return ModePolicy::synchronize_priority_layers(options); }

    template<typename Handler>
    static void on_start_search(Handler& handler, const UnextendedNodeBuilderView<Kind>& node, ygg::float_t)
    { handler.on_start_search(node); }

    template<typename Handler>
    static void on_finish_priority_layer(Handler& handler, ygg::float_t priority, const Statistics& statistics)
    { handler.on_finish_layer(static_cast<ygg::uint_t>(priority), statistics); }

private:
    ygg::uint_t m_current_layer { 0 };
    urd::Queue<PoppedEntry, urd::fifo> m_openlist;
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
