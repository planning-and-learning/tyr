// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_GBFS_LAZY_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_GBFS_LAZY_HPP_

#include "alternating_open_list.hpp"
#include "engine.hpp"
#include "parent_state.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp"
#include "tyr/planning/environments/deterministic/algorithms/gbfs_lazy/event_handler.hpp"
#include "tyr/planning/successors/applicability.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <tuple>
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
    /// Whether it leaves a goal that reads derived atoms to the expansion of a state, which evaluates the axioms.
    static constexpr bool tests_derived_goals_on_expansion = true;
    /// Whether it orders nodes by the metric (breaks ties by g, the metric): what require_search_metric checks a task's metric for.
    static constexpr bool orders_by_metric = true;
    static constexpr bool supports_priority_layer_synchronization = false;
    static constexpr bool emits_priority_layer_events = false;

    struct SearchNode
    {
        ygg::float_t g_value { std::numeric_limits<ygg::float_t>::infinity() };
        ParentState parent_state { ParentPolicy::no_parent() };
        SearchNodeStatus status { SearchNodeStatus::NEW };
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
        urd::index<UnextendedState<Kind>> state {};
        ygg::uint_t step {};

        [[nodiscard]] KeyType key() const { return std::make_tuple(h_value, g_value, step); }
    };

    struct PoppedEntry
    {
        urd::index<UnextendedState<Kind>> state;
    };

    LazyGBFSPolicy(Heuristic<Kind>& heuristic, const Options& options) : m_heuristic(&heuristic), m_options(&options) {}

    void initialize_start(SearchNode& start, ygg::float_t g_value, ygg::float_t h_value)
    {
        m_start_h_value = h_value;
        start.status = h_value == std::numeric_limits<ygg::float_t>::infinity() ? SearchNodeStatus::DEAD_END : SearchNodeStatus::OPEN;
        start.g_value = g_value;
    }

    [[nodiscard]] ygg::float_t start_priority() const noexcept { return m_start_h_value; }

    void open_start(urd::index<UnextendedState<Kind>> state, const SearchNode& search_node)
    { m_openlist.push(QueueEntry { search_node.g_value, m_start_h_value, state, m_step++ }, false); }

    [[nodiscard]] bool empty() const { return m_openlist.empty(); }

    PoppedEntry pop() { return PoppedEntry { m_openlist.pop().state }; }

    [[nodiscard]] bool should_discard(const PoppedEntry&, ygg::float_t) const noexcept { return false; }

    template<typename EvaluateUnlocked, typename ImproveBestH, typename EmitEvent, typename FinishPriorityLayer>
    ExpansionResult prepare_expansion(const PoppedEntry&,
                                      const UnextendedNodeBuilderView<Kind>& node,
                                      const ExtendedStateBuilderView<Kind>& state,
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
                const auto h_value = ygg::FloatTolerance<ygg::float_t>::canonicalize(ParentPolicy::evaluate(*m_heuristic, search_node.parent_state, state));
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
                                                            const UnextendedNodeBuilderView<Kind>& node,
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
                                                       if constexpr (std::same_as<urd::view_kind_t<V>, ActionTransition>)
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
                                                       else if constexpr (std::same_as<urd::view_kind_t<V>, EndTransition>)
                                                           return true;
                                                       else
                                                           return false;
                                                   });
        return SuccessorMetadata { WorkerStateIndex<Kind> { worker, node.state().index() }, node.metric(), m_state_h_value, preferred };
    }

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
        return engine.accept_new_successor(
            worker,
            delivery,
            successor_node,
            delta,
            successor_search_node,
            is_new,
            emit_transition,
            [&](urd::index<UnextendedState<Kind>> state)
            { m_openlist.push(QueueEntry { successor_node.metric(), delivery.metadata.inherited_h_value, state, m_step++ }, delivery.metadata.preferred); });
    }

    template<typename Handler>
    static void on_start_search(Handler& handler, const UnextendedNodeBuilderView<Kind>& node, ygg::float_t priority)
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
            engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(i))).search.m_openlist.boost_preferred(engine.m_options->boost_preferred_queue);
        }
    }

private:
    Heuristic<Kind>* m_heuristic;
    const Options* m_options;
    ygg::float_t m_start_h_value { 0 };
    ygg::float_t m_state_h_value { 0 };
    const urd::Set<formalism::ActionRowView>* m_relaxed_plan { nullptr };
    AlternatingOpenList<QueueEntry> m_openlist;
    ygg::uint_t m_step { 0 };
};

// Search nodes and queue entries are dense in hot loops; these sizes guard their layout.
static_assert(sizeof(LazyGBFSPolicy<LiftedTag, SequentialSearch>::SearchNode) == 4 * sizeof(ygg::float_t));
static_assert(sizeof(LazyGBFSPolicy<GroundTag, SequentialSearch>::SearchNode) == 4 * sizeof(ygg::float_t));
static_assert(sizeof(LazyGBFSPolicy<LiftedTag, SequentialSearch>::QueueEntry) == 3 * sizeof(ygg::float_t));
static_assert(sizeof(LazyGBFSPolicy<GroundTag, SequentialSearch>::QueueEntry) == 3 * sizeof(ygg::float_t));

}

#endif
