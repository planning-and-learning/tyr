// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_GBFS_LAZY_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_GBFS_LAZY_HPP_

#include "engine.hpp"
#include "parent_state.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp"
#include "tyr/planning/environments/deterministic/algorithms/gbfs_lazy/event_handler.hpp"
#include "tyr/planning/successors/applicability.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <limits>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <urd/repr/queues/queue.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning::detail
{

template<TaskKind Kind, SearchKind Search>
class LazyGBFSPolicy
{
public:
    using ParentPolicy = ParentStatePolicy<Kind, Search>;
    using SearchTag = Search;
    using Options = gbfs_lazy::Options<Kind>;
    using EventHandlerPtr = gbfs_lazy::EventHandlerPtr<Kind>;
    using WorkerEventHandlerPtr = gbfs_lazy::WorkerEventHandlerPtr<Kind>;
    using ParentState = typename ParentPolicy::Type;
    static constexpr bool terminate_on_goal = true;
    /// Whether it orders nodes by the metric (breaks ties by g, the metric): what require_search_metric checks a task's metric for.
    static constexpr bool orders_by_metric = true;
    static constexpr bool supports_priority_layer_synchronization = false;
    static constexpr bool emits_priority_layer_events = false;

    struct SearchNode
    {
        ygg::float_t g_value {};
        ParentState parent_state;
        SearchNodeStatus status {};
        /// What its path accumulated (total-cost, total-time): what its successors continue.
        Accumulators accumulators;
    };

    struct SuccessorMetadata
    {
        WorkerStateIndex<Kind> parent;
        ygg::float_t source_g_value;
        ygg::float_t inherited_h_value;
        bool preferred;
    };

    struct QueueEntry
    {
        using KeyType = std::tuple<ygg::float_t, ygg::float_t, ygg::uint_t>;

        ygg::float_t g_value {};
        ygg::float_t h_value {};
        urd::index<State<Kind>> state {};
        ygg::uint_t step {};

        [[nodiscard]] KeyType key() const { return std::make_tuple(h_value, g_value, step); }
    };

    struct PoppedEntry
    {
        urd::index<State<Kind>> state;
    };

    LazyGBFSPolicy(Heuristic<Kind>& heuristic, const Options& options) : m_heuristic(&heuristic), m_options(&options) {}

    SearchNode& initialize_start(urd::index<State<Kind>> state, ygg::float_t g_value, ygg::float_t h_value)
    {
        m_start_h_value = h_value;
        auto& start = search_node(state);
        start.status = h_value == std::numeric_limits<ygg::float_t>::infinity() ? SearchNodeStatus::DEAD_END : SearchNodeStatus::OPEN;
        start.g_value = g_value;
        return start;
    }

    [[nodiscard]] ygg::float_t start_priority() const noexcept { return m_start_h_value; }

    void open_start(urd::index<State<Kind>> state, const SearchNode& search_node)
    { m_openlists[standard_list].push(QueueEntry { search_node.g_value, m_start_h_value, state, m_step++ }); }

    [[nodiscard]] bool empty() const { return m_openlists[preferred_list].empty() && m_openlists[standard_list].empty(); }

    /// Alternates between the preferred and the standard open list: m_weights[i] pops from list i before switching.
    PoppedEntry pop()
    {
        m_weights[preferred_list] += m_pending_preferred_boost.exchange(0, std::memory_order_relaxed);
        if (m_openlists[m_current].empty() || m_num_current_pops >= m_weights[m_current])
        {
            m_current = 1 - m_current;
            while (m_openlists[m_current].empty())
                m_current = 1 - m_current;
            m_num_current_pops = 0;
        }
        const auto state = m_openlists[m_current].top().state;
        m_openlists[m_current].pop();
        ++m_num_current_pops;
        m_weights[preferred_list] = std::max(m_weights[preferred_list] - 1, size_t { 1 });
        return PoppedEntry { state };
    }

    // Best-h progress is detected while another worker may own this queue, so defer the local weight update without nesting worker locks.
    void queue_preferred_boost(size_t boost) noexcept { m_pending_preferred_boost.fetch_add(boost, std::memory_order_relaxed); }

    [[nodiscard]] bool should_discard(const PoppedEntry&, ygg::float_t) const noexcept { return false; }

    SearchNode& search_node(urd::index<State<Kind>> state)
    {
        static const auto default_node =
            SearchNode { std::numeric_limits<ygg::float_t>::infinity(), ParentPolicy::no_parent(), SearchNodeStatus::NEW, Accumulators {} };
        return detail::search_node(state, m_search_nodes, default_node);
    }

    template<typename EvaluateUnlocked, typename ImproveBestH, typename EmitEvent, typename FinishPriorityLayer>
    ExpansionResult prepare_expansion(const PoppedEntry&,
                                      const NodeBuilderView<Kind>& node,
                                      SearchNode& search_node,
                                      Statistics& statistics,
                                      EvaluateUnlocked&& evaluate_unlocked,
                                      ImproveBestH&& improve_best_h,
                                      EmitEvent&& emit_event,
                                      FinishPriorityLayer&&)
    {
        statistics.increment_num_expanded();
        std::forward<EmitEvent>(emit_event)([&](auto& handler) { handler.on_expand_node(node); });

        m_state_h_value = std::forward<EvaluateUnlocked>(evaluate_unlocked)(
            [&]
            {
                const auto h_value = ygg::FloatTolerance<ygg::float_t>::canonicalize(m_heuristic->evaluate(node.state().unpack()));
                if (std::isnan(h_value))
                    throw std::runtime_error("GBFS heuristic value is NaN.");
                if (h_value != std::numeric_limits<ygg::float_t>::infinity())
                    static_cast<void>(std::forward<ImproveBestH>(improve_best_h)(h_value, [&](auto& handler) { handler.on_new_best_h_value(h_value); }));
                return h_value;
            });
        if (m_state_h_value == std::numeric_limits<ygg::float_t>::infinity())
        {
            statistics.increment_num_deadends();
            search_node.status = SearchNodeStatus::DEAD_END;
            return ExpansionResult::SKIP;
        }

        m_relaxed_plan = m_options->use_preferred_actions ? m_heuristic->relaxed_plan() : nullptr;
        search_node.status = SearchNodeStatus::CLOSED;
        return ExpansionResult::EXPAND;
    }

    [[nodiscard]] SuccessorMetadata make_successor_metadata(urd::index<Worker> worker,
                                                            const NodeBuilderView<Kind>& node,
                                                            const TransitionLabel<Kind>& transition,
                                                            formalism::Builder& builder) const
    {
        // Successors are applicable in the evaluated state, so the preferred ones are its relaxed plan's applicable actions:
        // an action in it, and every end (each open action's ended fact is a goal of the relaxed plan, RunPredicates);
        // timed initial literals are in none.
        const auto preferred = m_relaxed_plan
                               && visit_transition(transition,
                                                   [&]<typename V>(const V& view)
                                                   {
                                                       if constexpr (std::same_as<typename urd::view_kind<V>::type, ActionTransition>)
                                                           return urd::visit_view(view.binding(),
                                                                                  [&](const auto& row)
                                                                                  {
                                                                                      // Its record in the task's repository, of either form,
                                                                                      // found inserting nothing (a row nothing interned is in no
                                                                                      // relaxed plan).
                                                                                      const auto found =
                                                                                          node.context().task()->repository()->find(row, builder);
                                                                                      return found.has_value() && m_relaxed_plan->contains(*found);
                                                                                  });
                                                       else if constexpr (std::same_as<typename urd::view_kind<V>::type, EndTransition>)
                                                           return true;
                                                       else
                                                           return false;
                                                   });
        return SuccessorMetadata { WorkerStateIndex<Kind> { worker, node.state().index() }, node.metric(), m_state_h_value, preferred };
    }

    void open_successor(urd::index<State<Kind>> state, ygg::float_t g_value, ygg::float_t h_value, SearchNodeStatus, bool is_preferred)
    { m_openlists[is_preferred ? preferred_list : standard_list].push(QueueEntry { g_value, h_value, state, m_step++ }); }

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
        successor_search_node.parent_state = ParentPolicy::make_parent(routed_successor.metadata.parent);
        successor_search_node.g_value = g_value;
        successor_search_node.accumulators = successor_node.accumulators();
        if (engine.m_execution.is_generated_goal(engine, worker, routed_successor, successor_state))
        {
            worker.statistics.increment_num_generated_successors();
            successor_search_node.status = SearchNodeStatus::GOAL;
            emit_transition(TransitionOutcome::GOAL);
            engine.solve(worker, successor_node);
            return AcceptanceResult::TERMINAL;
        }

        if (worker.pruning_strategy->should_prune_successor_state(source_state, successor_state, is_new))
        {
            successor_search_node.status = SearchNodeStatus::CLOSED;
            worker.statistics.increment_num_pruned();
            emit_transition(TransitionOutcome::PRUNED);
            return AcceptanceResult::DISCARDED;
        }

        worker.statistics.increment_num_generated_successors();
        // Give a candidate awaiting only timed literals a chance to finish before cheaper states with the same heuristic.
        const auto& task = *successor_node.context().task();
        const auto awaiting_literals = m_options->use_preferred_actions && timed_literals_due(successor_state.timeline())
                                       && std::ranges::empty(successor_state.timeline().open())
                                       && is_dynamically_applicable(task.task().goal(), StateContext<Kind>(task, successor_state));
        open_successor(successor_state.pack().index(),
                       g_value,
                       routed_successor.metadata.inherited_h_value,
                       successor_search_node.status,
                       routed_successor.metadata.preferred || awaiting_literals);
        emit_transition(TransitionOutcome::OPENED);
        return AcceptanceResult::QUEUED;
    }

    [[nodiscard]] const urd::Store<urd::sequence<SearchNode>, urd::stable_refs>& search_nodes() const noexcept { return m_search_nodes; }

    template<typename Handler>
    static void on_start_search(Handler& handler, const NodeBuilderView<Kind>& node, ygg::float_t priority)
    { handler.on_start_search(node, priority); }

    template<typename Handler>
    static constexpr void on_finish_priority_layer(Handler&, ygg::float_t, const Statistics&) noexcept
    {
    }

    template<typename Engine>
    static void boost_preferred_queues(Engine& engine)
    {
        if (!engine.m_options->use_preferred_actions)
            return;

        const auto num_workers = engine.num_workers();
        for (size_t i = 0; i < num_workers; ++i)
        {
            engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(i))).search.queue_preferred_boost(engine.m_options->boost_preferred_queue);
        }
    }

private:
    using Queue = urd::Store<urd::queue<QueueEntry>, urd::by_priority, urd::order_by<urd::by<&QueueEntry::key>>>;
    static constexpr size_t preferred_list = 0;
    static constexpr size_t standard_list = 1;

    Heuristic<Kind>* m_heuristic;
    const Options* m_options;
    ygg::uint_t m_step { 0 };
    ygg::float_t m_start_h_value { 0 };
    ygg::float_t m_state_h_value { 0 };
    const urd::Store<urd::set<formalism::ActionRowView>>* m_relaxed_plan { nullptr };
    urd::Store<urd::sequence<SearchNode>, urd::stable_refs> m_search_nodes;
    std::array<Queue, 2> m_openlists;
    std::array<size_t, 2> m_weights { 1, 1 };
    size_t m_current { preferred_list };
    size_t m_num_current_pops { 0 };
    std::atomic<size_t> m_pending_preferred_boost { 0 };
};

// Search nodes and queue entries are dense in hot loops; these sizes guard their layout.
static_assert(sizeof(LazyGBFSPolicy<LiftedTag, SequentialSearch>::SearchNode) == 4 * sizeof(ygg::float_t));
static_assert(sizeof(LazyGBFSPolicy<GroundTag, SequentialSearch>::SearchNode) == 4 * sizeof(ygg::float_t));
static_assert(sizeof(LazyGBFSPolicy<LiftedTag, SequentialSearch>::QueueEntry) == 3 * sizeof(ygg::float_t));
static_assert(sizeof(LazyGBFSPolicy<GroundTag, SequentialSearch>::QueueEntry) == 3 * sizeof(ygg::float_t));

}

#endif
