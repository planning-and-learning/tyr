// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_ENGINE_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_ENGINE_HPP_

#include "../repository_statistics.hpp"
#include "concepts.hpp"
#include "parent_state.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/plans/plans.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"
#include "tyr/planning/nodes/metric.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/require_same_task.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/states/worker_state_index.hpp"
#include "tyr/planning/strategies/goal.hpp"
#include "tyr/planning/strategies/pruning.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/transition_builder.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <ranges>
#include <span>
#include <stdexcept>
#include <urd/elements/clone.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/portable_shuffle.hpp>
#include <yggdrasil/formatting/cista_formatters.hpp>

namespace tyr::planning::detail
{

enum class ExpansionResult : uint8_t
{
    SKIP,
    EXPAND,
    GOAL,
};

/// The steps for a successor state `state` in `repository`: the lookup and, unless a state of its identity is registered
/// already, the over-all check in a temporal task and registering. Whether the transition can happen
/// (false: nothing is registered).
template<TaskKind Kind>
bool register_successor_state(SuccessorGenerator<Kind>& successor_generator,
                              StateRepository<Kind>& repository,
                              AxiomEvaluator<Kind>& axiom_evaluator,
                              UnextendedStateBuilder<Kind>& state)
{
    if (repository.find(state).has_value())
        return true;
    if (!successor_generator.applicable(SharedUnextendedStateBuilderView<Kind>::unowned(state, &repository), axiom_evaluator))
        return false;
    repository.insert(state);
    return true;
}

/// The worker's event handler: one the root handler makes, if there is a root handler.
template<typename Handler>
auto make_worker_event_handler(const std::shared_ptr<Handler>& handler, urd::index<Worker> index) -> decltype(handler->make_worker(index))
{ return handler ? handler->make_worker(index) : nullptr; }

/// A pointer to an object the caller keeps alive for the whole search; it owns nothing.
template<typename T>
std::shared_ptr<T> borrowed(T& object) noexcept
{ return std::shared_ptr<T>(std::shared_ptr<T> {}, &object); }

template<TaskKind Kind, SearchPolicyConcept<Kind> SearchPolicy, ExecutionPolicyConcept<Kind, SearchPolicy> ExecutionPolicy>
class SearchEngine
{
    friend SearchPolicy;
    friend ExecutionPolicy;

public:
    using SearchTag = SearchTagT<SearchPolicy>;
    using Options = OptionsT<SearchPolicy>;
    using SearchNode = SearchNodeT<SearchPolicy>;
    using WorkerExecutionState = typename ExecutionPolicy::WorkerState;

    using Delivery = detail::Delivery<Kind, SuccessorMetadataT<SearchPolicy>>;

    struct WorkerData
    {
        /// The root worker of a search borrows the caller's objects through non-owning (aliasing) pointers.
        WorkerData(urd::index<Worker> index_,
                   StateRepositoryPtr<Kind> state_repository_,
                   AxiomEvaluatorPtr<Kind> axiom_evaluator_,
                   SuccessorGeneratorPtr<Kind> successor_generator_,
                   HeuristicPtr<Kind> heuristic_,
                   size_t num_state_owners_,
                   const Options& options,
                   PruningStrategyPtr<Kind> pruning_strategy_,
                   GoalStrategyPtr<Kind> goal_strategy_,
                   WorkerEventHandlerPtrT<SearchPolicy> event_handler_) :
            index(index_),
            num_state_owners(num_state_owners_),
            state_repository(std::move(state_repository_)),
            axiom_evaluator(std::move(axiom_evaluator_)),
            successor_generator(std::move(successor_generator_)),
            environment(successor_generator, state_repository, axiom_evaluator),
            heuristic(std::move(heuristic_)),
            search(*heuristic, options),
            rng(options.random_seed + index.value),
            pruning_strategy(std::move(pruning_strategy_)),
            goal_strategy(std::move(goal_strategy_)),
            event_handler(std::move(event_handler_))
        { assert(num_state_owners > 0 && state_repository && axiom_evaluator && successor_generator && heuristic); }

        urd::index<UnextendedState<Kind>> search_node_index(urd::index<UnextendedState<Kind>> state) const noexcept
        { return ExecutionPolicy::search_node_index(state, index, num_state_owners); }

        /// The search node of a state, created on demand.
        SearchNode& search_node(urd::index<UnextendedState<Kind>> state)
        {
            const auto i = search_node_index(state).value;
            if (i >= search_nodes.size())
                search_nodes.resize(i + 1);
            return search_nodes[i];
        }

        urd::index<Worker> index;
        size_t num_state_owners { 1 };
        StateRepositoryPtr<Kind> state_repository;
        urd::Sequence<StateRepositoryPtr<Kind>> registration_repositories;
        AxiomEvaluatorPtr<Kind> axiom_evaluator;
        SuccessorGeneratorPtr<Kind> successor_generator;
        /// The worker's deterministic environment over its services: what generates its nodes' successors.
        Environment<DeterministicTag, Kind> environment;
        HeuristicPtr<Kind> heuristic;
        SearchPolicy search;
        urd::Sequence<SearchNode, urd::stable_refs> search_nodes;
        WorkerExecutionState execution;
        std::mt19937_64 rng;
        PruningStrategyPtr<Kind> pruning_strategy;
        GoalStrategyPtr<Kind> goal_strategy;
        Statistics statistics;
        /// The states it counts against its budget, the start included whichever worker owns it.
        ygg::uint_t num_states { 1 };
        WorkerEventHandlerPtrT<SearchPolicy> event_handler;
        /// The builders the worker's lookups in the task's repository take (a successor's binding found, never interned).
        formalism::Builder builder;
    };

    using Workers = WorkerPolicy<SearchTag, Kind, SearchPolicy, ExecutionPolicy, WorkerData>;

    static_assert(WorkerPolicyConcept<Workers, WorkerData, Kind, SearchPolicy>);

    /// The search over `environment`'s services (an environment that exists fits its task: its constructor checked it).
    static SearchResult<Kind> find_solution(Environment<DeterministicTag, Kind>& environment, Heuristic<Kind>& heuristic, const Options& options)
    {
        const auto search_start = std::chrono::steady_clock::now();
        ExecutionPolicy::validate(options);
        return SearchEngine(environment, heuristic, options, search_start).run(environment);
    }

    [[nodiscard]] size_t num_workers() const noexcept { return m_workers.size(); }

    WorkerData& worker(urd::index<Worker> index) noexcept { return m_workers.get(index); }

    std::optional<Statistics> collect_priority_layer_statistics()
    {
        if (!m_event_handler || !SearchPolicy::emits_priority_layer_events)
            return std::nullopt;

        auto statistics = Statistics {};
        for_each_worker([&](const auto& worker) { statistics.add(worker.statistics); });
        statistics.set_search_start_time_point(m_search_start_time_point);
        statistics.set_search_end_time_point(std::chrono::steady_clock::now());
        return statistics;
    }

    void on_finish_priority_layer(ygg::float_t priority, const Statistics& statistics)
    {
        call_root_event([&](auto& handler) { SearchPolicy::on_finish_priority_layer(handler, priority, statistics); });
    }

    void on_finish_priority_layer(ygg::float_t priority)
    {
        if (const auto statistics = collect_priority_layer_statistics())
            on_finish_priority_layer(priority, *statistics);
    }

    void worker_loop(WorkerData& worker)
    {
        try
        {
            worker_loop_impl(worker);
        }
        catch (...)
        {
            worker.statistics.set_search_end_time_point(std::chrono::steady_clock::now());
            throw;
        }
        worker.statistics.set_search_end_time_point(std::chrono::steady_clock::now());
    }

private:
    void worker_loop_impl(WorkerData& worker)
    {
        while (m_execution.begin_iteration(*this, worker))
        {
            if (m_execution.timed_out())
            {
                m_execution.set_terminal(SearchStatus::OUT_OF_TIME);
                m_execution.notify_if_stopped(*this);
                return;
            }

            if (m_execution.receive(*this, worker) || expand_one(worker))
                continue;

            const auto idle_start = std::chrono::steady_clock::now();
            m_execution.wait_for_work(*this, worker);
            worker.statistics.add_idle_time(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - idle_start));
            if (!m_execution.running())
                return;
        }
    }

    SearchEngine(const Environment<DeterministicTag, Kind>& environment,
                 Heuristic<Kind>& heuristic,
                 const Options& options,
                 std::chrono::steady_clock::time_point search_start) :
        m_task(environment.successor_generator()->task().get()),
        m_options(&options),
        m_event_handler(options.event_handler),
        m_search_start_time_point(search_start),
        m_start_node(tyr::planning::normalize_start_node(environment, options.start_node)),
        m_start_node_repository(environment.state_repository().get()),
        m_start_state(environment.axiom_evaluator()->extend(start_node().state().unpack())),
        m_execution(options.random_seed),
        m_workers(environment, heuristic, options, m_event_handler),
        m_goal_reads_derived_atoms(worker(urd::index<Worker>(0)).goal_strategy->reads_derived_atoms())
    { require_same_task<Kind>("find_solution(...): the heuristic belongs to a different task.", *environment.state_repository(), heuristic); }

    SearchResult<Kind> run(Environment<DeterministicTag, Kind>& environment)
    {
        auto status = SearchStatus::IN_PROGRESS;
        try
        {
            status = search();
            if (m_result.plan && formalism::is_temporal(m_task->task()))
            {
                const auto* repository = &m_result.plan->context();
                if (repository != environment.state_repository().get())
                    throw std::logic_error("find_solution(...): the plan is not in the environment's state repository.");
                auto plan = std::move(*m_result.plan).release();
                schedule_plan(environment, plan);
                m_result.plan.emplace(std::move(plan), repository);
            }
        }
        catch (...)
        {
            finalize(SearchStatus::FAILED);
            throw;
        }

        finalize(status);
        if (m_result.plan)
            call_root_event([&](auto& handler) { handler.on_solved(*m_result.plan); });
        return std::move(m_result);
    }

    SearchStatus search()
    {
        const auto deadline = m_options->search_budget.max_time ? std::optional(m_search_start_time_point + *m_options->search_budget.max_time) : std::nullopt;
        // A distributed search's processes leave together: only its execution decides that its time ran out.
        const auto timed_out = [&] { return !m_execution.distributed() && deadline && std::chrono::steady_clock::now() >= *deadline; };

        m_result.statistics.set_search_start_time_point(m_search_start_time_point);
        for_each_worker(
            [&](auto& worker)
            {
                worker.statistics.set_search_start_time_point(m_search_start_time_point);
                worker.statistics.set_search_end_time_point(m_search_start_time_point);
            });

        auto [start_owner, start_state_builder] = prepare_start_state();
        auto& root_worker = worker(urd::index<Worker>(0));

        if (!root_worker.goal_strategy->is_static_goal_satisfied(*m_task))
            return SearchStatus::UNSOLVABLE;

        if (root_worker.goal_strategy->is_dynamic_goal_satisfied(m_start_state, m_start_state))
        {
            auto plan = PlanBuilder<DeterministicTag, Kind>();
            urd::builder_of(plan.start_node, m_start_node_repository->builders()) = built_node<Kind>(start_node());
            m_result.plan.emplace(std::move(plan), m_start_node_repository);
            return SearchStatus::SOLVED;
        }

        // Count solve-local states, including an unsolved start. Existing repository population is ignored, but a pre-interned state counts when first
        // encountered, and an over-limit successor may already be interned. A satisfied start may solve even when this is zero.
        if (m_options->search_budget.max_num_states == 0)
            return SearchStatus::OUT_OF_STATES;

        if (timed_out())
            return SearchStatus::OUT_OF_TIME;

        auto& start_worker = worker(start_owner);
        const auto start_state = urd::resolve(*start_state_builder, *start_worker.state_repository);
        const auto start_state_index = start_state.pack().index();
        m_start = WorkerStateIndex<Kind> { m_execution.global_worker(start_owner), start_state_index };
        const auto start_g_value = ygg::FloatTolerance<ygg::float_t>::canonicalize(m_start_node.metric);

        if (start_worker.pruning_strategy->should_prune_state(start_state))
            return SearchStatus::EXHAUSTED;

        if (timed_out())
            return SearchStatus::OUT_OF_TIME;

        const auto start_h_value =
            ygg::FloatTolerance<ygg::float_t>::canonicalize(start_worker.heuristic->evaluate(start_worker.axiom_evaluator->extend(start_state.unpack())));
        if (std::isnan(start_h_value))
            throw std::runtime_error("find_solution(...): start heuristic value is NaN.");
        if (timed_out())
            return SearchStatus::OUT_OF_TIME;
        m_execution.initialize_best_h(start_h_value);
        auto& start_search_node = start_worker.search_node(start_state_index);
        start_worker.search.initialize_start(start_search_node, start_g_value, start_h_value);
        start_search_node.accumulators = Accumulators { m_start_node.total_cost, m_start_node.total_time };
        call_root_event([&](auto& handler) { SearchPolicy::on_start_search(handler, start_node(), start_worker.search.start_priority()); });

        if (start_search_node.status == SearchNodeStatus::DEAD_END)
        {
            start_worker.statistics.increment_num_deadends();
            return SearchStatus::UNSOLVABLE;
        }

        // In a distributed search, every process evaluates the start; the one owning it opens it.
        if (m_execution.owns_start())
            start_worker.search.open_start(start_state_index, start_search_node);
        m_execution.start(deadline, start_worker.search.start_priority(), *m_options);
        m_execution.invoke(*this);
        snapshot_statistics();
        if (const auto exception = m_execution.exception())
            std::rethrow_exception(exception);

        absorb_worker_statistics();
        const auto status = m_execution.status();
        if (status == SearchStatus::SOLVED)
        {
            const auto goal = m_execution.goal();
            assert(goal);
            m_result.plan = [&]
            {
                if constexpr (requires { m_execution.reconstruct_solution(*this, *goal); })
                    if (m_execution.distributed())
                        return m_execution.reconstruct_solution(*this, *goal);
                return m_workers.reconstruct_solution(*goal, *m_options);
            }();
        }
        return status;
    }

    std::pair<urd::index<Worker>, UnextendedStateBuilderHandle<Kind>> prepare_start_state()
    { return m_execution.prepare_start_state(*this, start_node().state().unpack()); }

    /// The start node, its state registered in the caller's repository.
    [[nodiscard]] UnextendedNodeBuilderView<Kind> start_node() const noexcept
    { return UnextendedNodeBuilderView<Kind>(&m_start_node, m_start_node_repository); }

    template<typename Callback>
    bool improve_best_h(ygg::float_t h_value, Callback&& callback)
    {
        return m_execution.improve_best_h(h_value,
                                          [&]
                                          {
                                              call_root_event(std::forward<Callback>(callback));
                                              if constexpr (requires { SearchPolicy::boost_preferred_queues(*this); })
                                                  SearchPolicy::boost_preferred_queues(*this);
                                          });
    }

    bool expand_one(WorkerData& worker)
    {
        auto prepared = std::optional<UnextendedNodeBuilder<Kind>> {};
        // The state of `prepared`, extended: the axioms are evaluated in the states expanded, not in those generated.
        auto extended = std::optional<OwnedExtendedStateBuilderView<Kind>> {};
        auto claimed = false;
        m_execution.with_worker_lock(
            worker,
            [&]<typename EvaluateUnlocked>(EvaluateUnlocked&& evaluate_unlocked)
            {
                if (!m_execution.can_expand_locked(*this, worker))
                    return;

                claimed = true;
                const auto entry = worker.search.pop();
                worker.statistics.increment_num_queue_pops();
                if (worker.search.should_discard(entry, m_execution.incumbent_cost()))
                    return;

                const auto is_stale = [](SearchNodeStatus status) { return status == SearchNodeStatus::CLOSED || status == SearchNodeStatus::DEAD_END; };
                if (is_stale(worker.search_node(entry.state).status))
                    return;

                auto is_goal = false;
                auto state = evaluate_unlocked(
                    [&]
                    {
                        auto decoded = worker.state_repository->registered_state(entry.state);
                        extended.emplace(
                            worker.axiom_evaluator->extend(SharedUnextendedStateBuilderView<Kind>::unowned(*decoded, worker.state_repository.get())));
                        if constexpr (SearchPolicy::tests_derived_goals_on_expansion)
                            is_goal = m_goal_reads_derived_atoms && worker.goal_strategy->is_dynamic_goal_satisfied(m_start_state, *extended);
                        return decoded;
                    });
                // Incoming successors can relax this node while its immutable state is being decoded.
                auto& search_node = worker.search_node(entry.state);
                if (!m_execution.running() || is_stale(search_node.status))
                    return;
                auto node = UnextendedNodeBuilder<Kind>();
                node.state = std::move(state);
                node.metric = search_node.g_value;
                node.total_cost = search_node.accumulators.total_cost;
                node.total_time = search_node.accumulators.total_time;
                const auto node_view = UnextendedNodeBuilderView<Kind>(&node, worker.state_repository.get());

                if (is_goal)
                {
                    search_node.status = SearchNodeStatus::GOAL;
                    solve(worker, node_view);
                    return;
                }

                const auto expansion_result = worker.search.prepare_expansion(
                    entry,
                    node_view,
                    *extended,
                    search_node,
                    worker.statistics,
                    std::forward<EvaluateUnlocked>(evaluate_unlocked),
                    [&]<typename Callback>(ygg::float_t h_value, Callback&& callback) { return improve_best_h(h_value, std::forward<Callback>(callback)); },
                    [&]<typename Callback>(Callback&& callback) { call_worker_event(worker, std::forward<Callback>(callback)); },
                    [&](ygg::float_t priority) { on_finish_priority_layer(priority); });
                if (expansion_result == ExpansionResult::GOAL)
                {
                    solve(worker, node_view);
                    return;
                }
                if (expansion_result == ExpansionResult::EXPAND)
                    prepared.emplace(std::move(node));
            });

        if (!claimed)
            return false;

        m_execution.notify_if_stopped(*this);
        if (prepared && m_execution.running())
        {
            const auto* repository = worker.state_repository.get();
            const auto node = SharedUnextendedNodeBuilderView<Kind>::unowned(*prepared, repository);
            const auto extended_node = ExtendedNodeBuilder<Kind> { .unextended = node, .state = std::move(extended) };
            expand_successors(worker, ExtendedNodeBuilderView<Kind>(&extended_node, repository));
        }
        m_execution.finish_expansion(*this);
        return true;
    }

    /// Accepts `delivery` at its owner `worker`, `delta` its state's changes from its parent's.
    template<typename EvaluateHeuristic>
    AcceptanceResult accept_successor(WorkerData& worker, const Delivery& delivery, const StateDelta& delta, EvaluateHeuristic&& evaluate_heuristic)
    {
        const auto successor_node = UnextendedNodeBuilderView<Kind>(&delivery.node, worker.state_repository.get());
        auto& successor_search_node = worker.search_node(successor_node.state().index());

        const auto is_new = successor_search_node.status == SearchNodeStatus::NEW;
        if (is_new && m_options->search_budget.max_num_states && worker.num_states++ >= *m_options->search_budget.max_num_states)
        {
            m_execution.set_terminal(SearchStatus::OUT_OF_STATES);
            return AcceptanceResult::TERMINAL;
        }

        return worker.search.accept_successor(*this,
                                              worker,
                                              delivery,
                                              successor_node,
                                              delta,
                                              successor_search_node,
                                              is_new,
                                              std::forward<EvaluateHeuristic>(evaluate_heuristic),
                                              [&](TransitionOutcome outcome)
                                              { call_worker_event(worker, [&](auto& handler) { handler.on_accept_successor(successor_node, outcome); }); });
    }

    /// Accepts a successor for a search that keeps the first path to a state: `open` queues the state.
    template<typename EmitTransition, typename Open>
    AcceptanceResult accept_new_successor(WorkerData& worker,
                                          const Delivery& delivery,
                                          const UnextendedNodeBuilderView<Kind>& successor_node,
                                          const StateDelta& delta,
                                          SearchNode& successor_search_node,
                                          bool is_new,
                                          EmitTransition emit_transition,
                                          Open open)
    {
        if (!is_new)
        {
            emit_transition(TransitionOutcome::DUPLICATE);
            return AcceptanceResult::DISCARDED;
        }

        const auto successor_state = successor_node.state().unpack();
        successor_search_node.status = SearchNodeStatus::OPEN;
        successor_search_node.parent_state = ParentStatePolicy<Kind, SearchTag>::make_parent(delivery.metadata.parent);
        successor_search_node.g_value = static_cast<decltype(successor_search_node.g_value)>(successor_node.metric());
        successor_search_node.accumulators = successor_node.accumulators();

        if (is_generated_goal(worker, successor_state, [&] { return worker.axiom_evaluator->extend(successor_state); }))
        {
            worker.statistics.increment_num_generated_successors();
            successor_search_node.status = SearchNodeStatus::GOAL;
            emit_transition(TransitionOutcome::GOAL);
            solve(worker, successor_node);
            return AcceptanceResult::TERMINAL;
        }

        if (worker.pruning_strategy->should_prune_successor_state(successor_state, delta, parent_is_start(delivery), is_new))
        {
            successor_search_node.status = SearchNodeStatus::CLOSED;
            worker.statistics.increment_num_pruned();
            emit_transition(TransitionOutcome::PRUNED);
            return AcceptanceResult::DISCARDED;
        }

        worker.statistics.increment_num_generated_successors();
        open(successor_state.pack().index());
        emit_transition(TransitionOutcome::OPENED);
        return AcceptanceResult::QUEUED;
    }

    /// Reports the transition from `source` by `label` to `successor` to `worker`'s event handler.
    void emit_generated(WorkerData& worker,
                        const UnextendedNodeBuilderView<Kind>& source,
                        const TransitionLabel<Kind>& label,
                        const UnextendedNodeBuilderView<Kind>& successor)
    {
        call_worker_event(worker, [&](auto& handler) { handler.on_generate_transition(source, label, successor); });
    }

    /// Whether `state`, which `worker` generated, is found to be a goal state by its search when it is generated: where the goal
    /// reads derived atoms, only by a search that does not leave it to the expansion, in the state that `extend` returns.
    template<typename Extend>
    bool is_generated_goal(WorkerData& worker, const UnextendedStateBuilderView<Kind>& state, Extend&& extend)
    {
        if (!m_goal_reads_derived_atoms)
            return worker.goal_strategy->is_unextended_goal_satisfied(m_start_state.unextended(), state);
        if constexpr (SearchPolicy::tests_derived_goals_on_expansion)
            return false;
        else
            return worker.goal_strategy->is_dynamic_goal_satisfied(m_start_state, std::forward<Extend>(extend)());
    }

    /// Whether `delivery`'s parent is the start state.
    bool parent_is_start(const Delivery& delivery) const noexcept
    { return delivery.metadata.parent.worker == m_start.worker && delivery.metadata.parent.state == m_start.state; }

    /// Expands `node`: each transition's deterministic successor state as the generator writes it (its binding borrowed,
    /// never interned), routed within the enumeration; shuffled, the transitions are arranged first.
    void expand_successors(WorkerData& worker, const ExtendedNodeBuilderView<Kind>& node)
    {
        auto options = SuccessorOptions<Kind> {};
        options.stop = [this] { return !m_execution.running(); };
        if (m_options->shuffle_successors)
            options.arrange = [&worker](std::span<const TransitionLabel<Kind>> /*labels*/, urd::Sequence<std::size_t>& order)
            { ygg::portable_shuffle(order.begin(), order.end(), worker.rng); };

        // Passed by reference (std::ref): a std::function of the lambda itself would allocate for its captures.
        const auto route = [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
        {
            // The label the enumeration built, and the state taken out of the successor's node (it gets a fresh one next).
            const auto transition = TransitionLabel<Kind>(&urd::built(successor.label), &node.context());
            auto metadata = worker.search.make_successor_metadata(m_execution.global_worker(worker.index), node.unextended(), transition, worker.builder);
            auto& target = urd::built(successor.node);
            return m_execution.route(*this,
                                     worker,
                                     node.unextended(),
                                     std::move(std::get<UnextendedStateBuilderHandle<Kind>>(target.state)),
                                     target.metric,
                                     accumulators_of(successor),
                                     transition,
                                     std::move(metadata))
                   != AcceptanceResult::TERMINAL;
        };
        worker.environment.for_each_successor(node, std::ref(route), options);
    }

    void solve(WorkerData& worker, const UnextendedNodeBuilderView<Kind>& node)
    {
        const auto goal = WorkerStateIndex<Kind> { m_execution.global_worker(worker.index), node.state().index() };
        if (m_execution.consider_goal(goal, node.metric(), SearchPolicy::terminate_on_goal))
            call_worker_event(worker, [&](auto& handler) { handler.on_expand_goal_node(node); });
    }

    void finalize(SearchStatus status)
    {
        m_execution.set_terminal(status);
        m_result.status = status;
        snapshot_statistics();
        // The task repository as the solve leaves it: a search interns no action binding; reconstructing its plan interns the
        // plan's.
        snapshot_task_repository_statistics(*m_task->repository(), m_result.statistics);
        call_root_event([&](auto& handler) { handler.on_end_search(status, m_result.statistics); });
    }

    void snapshot_statistics()
    {
        if (m_statistics_snapshotted)
            return;

        const auto search_end = std::chrono::steady_clock::now();
        auto num_registered_states = uint64_t { 0 };
        auto state_storage_memory_usage = size_t { 0 };
        m_execution.snapshot_worker_state_statistics(*this);

        m_result.worker_statistics.clear();
        m_result.worker_statistics.reserve(num_workers());
        for_each_worker(
            [&](auto& worker)
            {
                num_registered_states += worker.statistics.num_registered_states();
                state_storage_memory_usage += worker.statistics.state_storage_memory_usage();
                m_result.statistics.add(worker.statistics);
                m_result.worker_statistics.push_back(worker.statistics);
            });
        m_result.statistics.set_num_registered_states(num_registered_states);
        m_result.statistics.set_state_storage_memory_usage(state_storage_memory_usage);
        m_result.statistics.set_search_end_time_point(search_end);
        m_execution.reduce_statistics(m_result.statistics);
        m_statistics_snapshotted = true;
    }

    template<typename Callback>
    void for_each_worker(Callback&& callback)
    { m_workers.for_each(std::forward<Callback>(callback)); }

    /// Worker 0 holds the caller's components, whose summaries are printed: add the Datalog statistics of the other
    /// workers' copies. Runs after the worker threads joined.
    void absorb_worker_statistics()
    {
        auto& root = worker(urd::index<Worker>(0));
        for (size_t i = 1; i < num_workers(); ++i)
        {
            const auto& other = worker(urd::index<Worker>(static_cast<ygg::uint_t>(i)));
            root.heuristic->absorb_statistics(*other.heuristic);
            root.successor_generator->absorb_statistics(*other.successor_generator);
            root.axiom_evaluator->absorb_statistics(*other.axiom_evaluator);
        }
    }

    template<typename Callback>
    void call_root_event(Callback&& callback)
    {
        if (m_event_handler)
            std::forward<Callback>(callback)(*m_event_handler);
    }

    template<typename Callback>
    static void call_worker_event(WorkerData& worker, Callback&& callback)
    {
        if (worker.event_handler)
            std::forward<Callback>(callback)(*worker.event_handler);
    }

    Task<Kind>* m_task;
    const Options* m_options;
    EventHandlerPtrT<SearchPolicy> m_event_handler;
    std::chrono::steady_clock::time_point m_search_start_time_point;
    UnextendedNodeBuilder<Kind> m_start_node;
    const StateRepository<Kind>* m_start_node_repository;
    /// The start node's state, extended: what the goal strategies are seeded by.
    OwnedExtendedStateBuilderView<Kind> m_start_state;
    WorkerStateIndex<Kind> m_start {};
    ExecutionPolicy m_execution;
    Workers m_workers;
    /// Whether states are tested for the goal extended (GoalStrategy::reads_derived_atoms).
    bool m_goal_reads_derived_atoms;
    SearchResult<Kind> m_result;
    bool m_statistics_snapshotted { false };
};

}

#endif
