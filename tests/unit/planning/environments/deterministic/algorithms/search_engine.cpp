// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/environments/deterministic/algorithms/search_engine/astar_eager.hpp"
#include "planning/environments/deterministic/algorithms/search_engine/gbfs_lazy.hpp"
#include "planning/environments/deterministic/algorithms/search_engine/parallel.hpp"
#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "planning/parser.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/astar_eager.hpp"
#include "tyr/planning/environments/deterministic/algorithms/astar_eager/event_handler.hpp"
#include "tyr/planning/environments/deterministic/algorithms/brfs.hpp"
#include "tyr/planning/environments/deterministic/algorithms/brfs/event_handler.hpp"
#include "tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp"
#include "tyr/planning/environments/deterministic/algorithms/gbfs_lazy/event_handler.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/event_handler.hpp"
#include "tyr/planning/environments/deterministic/algorithms/siw.hpp"
#include "tyr/planning/environments/deterministic/algorithms/state_routing/dist_hash.hpp"
#include "tyr/planning/environments/deterministic/algorithms/state_routing/dist_hash_concepts.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/environments/deterministic/plans/plans.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/heuristics/blind.hpp"
#include "tyr/planning/heuristics/goal_count.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"
#include "tyr/planning/heuristics/lmcut.hpp"
#include "tyr/planning/heuristics/rpg_add.hpp"
#include "tyr/planning/heuristics/rpg_ff.hpp"
#include "tyr/planning/heuristics/rpg_max.hpp"
#include "tyr/planning/nodes/node_builder.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/states/timeline_parts.hpp"
#include "tyr/planning/strategies/goal.hpp"
#include "tyr/planning/strategies/pruning.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <gtest/gtest.h>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <semaphore>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <urd/elements/child.hpp>
#include <urd/elements/content.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/execution/onetbb.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::tests
{
namespace
{

using GroundSearchPolicy = tyr::planning::detail::EagerAStarPolicy<GroundTag, tyr::planning::ParallelSearch>;
using GroundRoutingPolicy = tyr::planning::detail::SharedStatePolicy<GroundTag>;
using GroundExecutionPolicy = tyr::planning::detail::ParallelExecutionPolicy<GroundTag, GroundSearchPolicy, GroundRoutingPolicy>;
using LiftedSearchPolicy = tyr::planning::detail::EagerAStarPolicy<LiftedTag, tyr::planning::ParallelSearch>;
using LiftedRoutingPolicy = tyr::planning::detail::SharedStatePolicy<LiftedTag>;
using LiftedExecutionPolicy = tyr::planning::detail::ParallelExecutionPolicy<LiftedTag, LiftedSearchPolicy, LiftedRoutingPolicy>;

static_assert(tyr::planning::detail::SearchPolicyConcept<GroundSearchPolicy, GroundTag>);
static_assert(tyr::planning::detail::StateRoutingPolicyConcept<GroundRoutingPolicy, GroundTag>);
static_assert(tyr::planning::detail::ExecutionPolicyConcept<GroundExecutionPolicy, GroundTag, GroundSearchPolicy>);
static_assert(tyr::planning::detail::SearchPolicyConcept<LiftedSearchPolicy, LiftedTag>);
static_assert(tyr::planning::detail::StateRoutingPolicyConcept<LiftedRoutingPolicy, LiftedTag>);
static_assert(tyr::planning::detail::ExecutionPolicyConcept<LiftedExecutionPolicy, LiftedTag, LiftedSearchPolicy>);
static_assert(!tyr::planning::detail::SearchPolicyConcept<GroundSearchPolicy, LiftedTag>);
static_assert(!tyr::planning::detail::StateRoutingPolicyConcept<GroundRoutingPolicy, LiftedTag>);
static_assert(!tyr::planning::detail::ExecutionPolicyConcept<GroundExecutionPolicy, LiftedTag, LiftedSearchPolicy>);
static_assert(!tyr::planning::detail::SearchPolicyConcept<int, GroundTag>);
static_assert(!tyr::planning::detail::StateRoutingPolicyConcept<int, GroundTag>);
static_assert(!tyr::planning::detail::ExecutionPolicyConcept<int, GroundTag, GroundSearchPolicy>);

struct TaskPair
{
    tyr::planning::TaskPtr<LiftedTag> lifted;
    tyr::planning::TaskPtr<GroundTag> ground;
};

TaskPair make_task_pair(tyr::planning::TaskPtr<LiftedTag> lifted)
{
    auto execution_context = ygg::ExecutionContext::create(1);
    auto ground = lifted->instantiate_ground_task(*execution_context).task;
    if (!ground)
        throw std::runtime_error("Failed to instantiate parallel-search edge-case task.");
    return { std::move(lifted), std::move(ground) };
}

TaskPair parse_tasks(const std::filesystem::path& domain, const std::filesystem::path& problem)
{
    const auto fixture_root = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/algorithms";
    return make_task_pair(tyr::planning::Task<LiftedTag>::create(make_test_parser(fixture_root / domain).parse_task(fixture_root / problem)));
}

TaskPair parse_tasks(const std::filesystem::path& problem) { return parse_tasks("parallel_search_edge_cases_domain.pddl", problem); }

TaskPair parse_transport_tasks(const std::filesystem::path& problem)
{
    const auto fixture_root = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/algorithms";
    const auto benchmark_root = std::filesystem::path(BENCHMARKS_DIR);
    return make_task_pair(
        tyr::planning::Task<LiftedTag>::create(make_test_parser(benchmark_root / "classical/tests/transport/domain.pddl").parse_task(fixture_root / problem)));
}

TaskPair parse_pruned_improvement_tasks() { return parse_transport_tasks("parallel_astar_pruned_improvement.pddl"); }

template<TaskKind Kind>
struct SearchContext
{
    ygg::ExecutionContextPtr execution_context;
    tyr::planning::StateRepositoryPtr<Kind> repository;
    tyr::planning::AxiomEvaluatorPtr<Kind> axiom_evaluator;
    tyr::planning::SuccessorGeneratorPtr<Kind> successor_generator;
    std::shared_ptr<tyr::planning::Environment<tyr::DeterministicTag, Kind>> environment;
    /// The state ownership a parallel search over this context uses.
    tyr::planning::StateOwnership ownership;
};

template<TaskKind Kind>
SearchContext<Kind> make_search_context(const tyr::planning::TaskPtr<Kind>& task, bool shared = false, size_t num_datalog_threads = 1)
{
    auto execution_context = ygg::ExecutionContext::create(num_datalog_threads);
    auto axiom_evaluator = tyr::planning::AxiomEvaluator<Kind>::create(task, execution_context);
    auto repository = tyr::planning::StateRepository<Kind>::create(task);
    auto successor_generator = tyr::planning::SuccessorGenerator<Kind>::create(task, execution_context);
    auto environment = std::make_shared<tyr::planning::Environment<tyr::DeterministicTag, Kind>>(successor_generator, repository, axiom_evaluator);
    return { std::move(execution_context),
             std::move(repository),
             std::move(axiom_evaluator),
             std::move(successor_generator),
             std::move(environment),
             shared ? tyr::planning::StateOwnership::SHARED : tyr::planning::StateOwnership::DISTRIBUTED };
}

template<TaskKind Kind>
class GoalAsDeadEndHeuristic final : public tyr::planning::Heuristic<Kind>
{
public:
    using tyr::planning::Heuristic<Kind>::evaluate;

    explicit GoalAsDeadEndHeuristic(tyr::planning::TaskPtr<Kind> task) : m_task(std::move(task)), m_goal(m_task->task().goal()) {}

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override { m_goal = goal; }

    ygg::float_t evaluate(const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& state) override
    {
        const auto context = tyr::planning::StateContext<Kind>(*m_task, state);
        return tyr::planning::is_dynamically_applicable(m_goal, context) ? std::numeric_limits<ygg::float_t>::infinity() : 0;
    }

    [[nodiscard]] tyr::planning::HeuristicPtr<Kind> make_worker(ygg::ExecutionContextPtr) const override
    {
        auto worker = std::make_shared<GoalAsDeadEndHeuristic>(m_task);
        worker->set_goal(m_goal);
        return worker;
    }

private:
    tyr::planning::TaskPtr<Kind> m_task;
    formalism::ConjunctiveConditionView<GroundTag> m_goal;
};

template<TaskKind Kind>
class NullWorkerHeuristic final : public tyr::planning::Heuristic<Kind>
{
public:
    using tyr::planning::Heuristic<Kind>::evaluate;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag>) override {}

    ygg::float_t evaluate(const tyr::planning::StateBuilderView<Kind>&) override { return 0; }

    [[nodiscard]] tyr::planning::HeuristicPtr<Kind> make_worker(ygg::ExecutionContextPtr) const override { return nullptr; }
};

template<TaskKind Kind>
class WorkerContextRecordingHeuristic final : public tyr::planning::Heuristic<Kind>
{
public:
    using tyr::planning::Heuristic<Kind>::evaluate;

    explicit WorkerContextRecordingHeuristic(urd::Store<urd::sequence<size_t>>& worker_threads) : m_worker_threads(&worker_threads) {}

    void set_goal(formalism::ConjunctiveConditionView<GroundTag>) override {}

    ygg::float_t evaluate(const tyr::planning::StateBuilderView<Kind>&) override { return 0; }

    [[nodiscard]] tyr::planning::HeuristicPtr<Kind> make_worker(ygg::ExecutionContextPtr execution_context) const override
    {
        m_worker_threads->push_back(execution_context->num_threads());
        return std::make_shared<WorkerContextRecordingHeuristic>(*m_worker_threads);
    }

private:
    urd::Store<urd::sequence<size_t>>* m_worker_threads;
};

template<typename V>
bool is_at_location(const V& state, const formalism::Repository& repository, std::string_view location)
{
    return std::ranges::any_of(state.fluent_fact_index_values(),
                               [&](const auto fact_data)
                               {
                                   const auto atom = urd::resolve(urd::data<formalism::FDRFact<formalism::FluentTag>>(fact_data), repository).atom();
                                   return atom && atom->predicate().name().str() == "at" && atom->row().template resolve<tyr::formalism::Object>().size() == 2
                                          && atom->row().template resolve<tyr::formalism::Object>().back().name().str() == location;
                               });
}

struct AStarHeuristicGate
{
    std::counting_semaphore<8> target_started { 0 };
    std::counting_semaphore<8> target_continue { 0 };
    std::atomic_size_t num_evaluations { 0 };
    std::atomic_size_t num_target_evaluations { 0 };
    std::atomic_bool transition_seen { false };
};

template<TaskKind Kind>
class GatedLocationHeuristic final : public tyr::planning::Heuristic<Kind>
{
public:
    using tyr::planning::Heuristic<Kind>::evaluate;

    GatedLocationHeuristic(tyr::planning::TaskPtr<Kind> task,
                           std::shared_ptr<AStarHeuristicGate> gate,
                           std::string_view target_location,
                           std::optional<std::string_view> wait_location = std::nullopt) :
        m_task(std::move(task)),
        m_gate(std::move(gate)),
        m_target_location(target_location),
        m_wait_location(wait_location)
    {
    }

    void set_goal(formalism::ConjunctiveConditionView<GroundTag>) override {}

    ygg::float_t evaluate(const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& state) override
    {
        m_gate->num_evaluations.fetch_add(1, std::memory_order_relaxed);
        if (m_wait_location && is_at_location(state, *m_task->repository(), *m_wait_location)
            && !m_gate->target_started.try_acquire_for(std::chrono::seconds(5)))
            throw std::runtime_error("Timed out waiting for the target heuristic evaluation.");

        if (is_at_location(state, *m_task->repository(), m_target_location))
        {
            m_gate->num_target_evaluations.fetch_add(1, std::memory_order_relaxed);
            m_gate->target_started.release();
            if (!m_gate->target_continue.try_acquire_for(std::chrono::seconds(5)))
                throw std::runtime_error("Timed out waiting for the competing transition.");
        }
        return 0;
    }

    [[nodiscard]] tyr::planning::HeuristicPtr<Kind> make_worker(ygg::ExecutionContextPtr) const override
    { return std::make_shared<GatedLocationHeuristic>(m_task, m_gate, m_target_location, m_wait_location); }

private:
    tyr::planning::TaskPtr<Kind> m_task;
    std::shared_ptr<AStarHeuristicGate> m_gate;
    std::string_view m_target_location;
    std::optional<std::string_view> m_wait_location;
};

template<TaskKind Kind>
class LocationThrowingHeuristic final : public tyr::planning::Heuristic<Kind>
{
public:
    using tyr::planning::Heuristic<Kind>::evaluate;

    LocationThrowingHeuristic(tyr::planning::TaskPtr<Kind> task, std::string_view location) : m_task(std::move(task)), m_location(location) {}

    void set_goal(formalism::ConjunctiveConditionView<GroundTag>) override {}

    ygg::float_t evaluate(const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& state) override
    {
        if (is_at_location(state, *m_task->repository(), m_location))
            throw std::runtime_error("Successor heuristic evaluation failed.");
        return 0;
    }

    [[nodiscard]] tyr::planning::HeuristicPtr<Kind> make_worker(ygg::ExecutionContextPtr) const override
    { return std::make_shared<LocationThrowingHeuristic>(m_task, m_location); }

private:
    tyr::planning::TaskPtr<Kind> m_task;
    std::string_view m_location;
};

template<TaskKind Kind>
class ReleasingAStarWorkerEventHandler final : public tyr::planning::astar_eager::WorkerEventHandler<Kind>
{
public:
    ReleasingAStarWorkerEventHandler(std::shared_ptr<AStarHeuristicGate> gate, tyr::planning::TransitionOutcome expected) :
        m_gate(std::move(gate)),
        m_expected(expected)
    {
    }

    void on_generate_transition(const tyr::planning::NodeBuilderView<Kind>&,
                                const tyr::planning::TransitionLabel<Kind>&,
                                const tyr::planning::NodeBuilderView<Kind>&,
                                tyr::planning::TransitionOutcome outcome) override
    {
        if (outcome == m_expected && !m_gate->transition_seen.exchange(true, std::memory_order_relaxed))
            m_gate->target_continue.release();
    }

private:
    std::shared_ptr<AStarHeuristicGate> m_gate;
    tyr::planning::TransitionOutcome m_expected;
};

template<TaskKind Kind>
class ReleasingAStarEventHandler final : public tyr::planning::astar_eager::EventHandler<Kind>
{
public:
    ReleasingAStarEventHandler(std::shared_ptr<AStarHeuristicGate> gate, tyr::planning::TransitionOutcome expected) :
        m_gate(std::move(gate)),
        m_expected(expected)
    {
    }

    void on_start_search(const tyr::planning::NodeBuilderView<Kind>&, ygg::float_t) override {}

    void on_end_search(tyr::planning::SearchStatus, const tyr::planning::Statistics&) override {}

    void on_solved(const tyr::planning::PlanBuilderView<tyr::DeterministicTag, Kind>&) override {}

    tyr::planning::astar_eager::WorkerEventHandlerPtr<Kind> make_worker(urd::index<tyr::planning::Worker>) override
    { return std::make_unique<ReleasingAStarWorkerEventHandler<Kind>>(m_gate, m_expected); }

private:
    std::shared_ptr<AStarHeuristicGate> m_gate;
    tyr::planning::TransitionOutcome m_expected;
};

template<TaskKind Kind>
class RecordingAStarLayerEventHandler final : public tyr::planning::astar_eager::EventHandler<Kind>
{
public:
    urd::Store<urd::sequence<std::pair<ygg::float_t, tyr::planning::Statistics>>> snapshots;
    std::optional<tyr::planning::SearchStatus> end_status;
    std::optional<ygg::float_t> solved_metric;
    urd::Store<urd::sequence<ygg::float_t>> times;
    urd::Store<urd::sequence<ygg::float_t>> durations;

    void on_start_search(const tyr::planning::NodeBuilderView<Kind>&, ygg::float_t) override {}

    void on_finish_f_layer(ygg::float_t f_value, const tyr::planning::Statistics& statistics) override { snapshots.emplace_back(f_value, statistics); }

    void on_end_search(tyr::planning::SearchStatus status, const tyr::planning::Statistics&) override
    {
        EXPECT_FALSE(end_status);
        end_status = status;
    }

    void on_solved(const tyr::planning::PlanBuilderView<tyr::DeterministicTag, Kind>& plan) override
    {
        EXPECT_EQ(end_status, tyr::planning::SearchStatus::SOLVED);
        EXPECT_FALSE(solved_metric);
        solved_metric = plan.metric();
        for (const auto time : plan.times())
            times.push_back(time);
        for (const auto duration : plan.durations())
            durations.push_back(duration);
    }
};

template<TaskKind Kind>
class ThrowingHeuristic final : public tyr::planning::Heuristic<Kind>
{
public:
    using tyr::planning::Heuristic<Kind>::evaluate;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag>) override {}

    ygg::float_t evaluate(const tyr::planning::StateBuilderView<Kind>&) override { throw std::runtime_error("Unexpected heuristic evaluation."); }

    [[nodiscard]] tyr::planning::HeuristicPtr<Kind> make_worker(ygg::ExecutionContextPtr) const override { return std::make_shared<ThrowingHeuristic>(); }
};

template<TaskKind Kind>
class GoalAsThrowingHeuristic final : public tyr::planning::Heuristic<Kind>
{
public:
    using tyr::planning::Heuristic<Kind>::evaluate;

    explicit GoalAsThrowingHeuristic(tyr::planning::TaskPtr<Kind> task) : m_task(std::move(task)), m_goal(m_task->task().goal()) {}

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override { m_goal = goal; }

    ygg::float_t evaluate(const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& state) override
    {
        const auto context = tyr::planning::StateContext<Kind>(*m_task, state);
        if (tyr::planning::is_dynamically_applicable(m_goal, context))
            throw std::runtime_error("Successor heuristic evaluation failed.");
        return 0;
    }

    [[nodiscard]] tyr::planning::HeuristicPtr<Kind> make_worker(ygg::ExecutionContextPtr) const override
    {
        auto worker = std::make_shared<GoalAsThrowingHeuristic>(m_task);
        worker->set_goal(m_goal);
        return worker;
    }

private:
    tyr::planning::TaskPtr<Kind> m_task;
    formalism::ConjunctiveConditionView<GroundTag> m_goal;
};

template<TaskKind Kind>
class InfiniteHeuristic final : public tyr::planning::Heuristic<Kind>
{
public:
    using tyr::planning::Heuristic<Kind>::evaluate;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag>) override {}

    ygg::float_t evaluate(const tyr::planning::StateBuilderView<Kind>&) override { return std::numeric_limits<ygg::float_t>::infinity(); }

    [[nodiscard]] tyr::planning::HeuristicPtr<Kind> make_worker(ygg::ExecutionContextPtr) const override { return std::make_shared<InfiniteHeuristic>(); }
};

template<TaskKind Kind>
class DuplicatePruningStrategy final : public tyr::planning::PruningStrategy<Kind>
{
public:
    [[nodiscard]] tyr::planning::PruningStrategyPtr<Kind> make_worker(urd::index<tyr::planning::Worker>) const override
    { return std::make_shared<DuplicatePruningStrategy>(); }

    bool should_prune_successor_state(const tyr::planning::StateBuilderView<Kind>&, const tyr::planning::StateBuilderView<Kind>&, bool is_new) override
    { return !is_new; }
};

template<TaskKind Kind>
class AlwaysPruningStrategy final : public tyr::planning::PruningStrategy<Kind>
{
public:
    [[nodiscard]] tyr::planning::PruningStrategyPtr<Kind> make_worker(urd::index<tyr::planning::Worker>) const override
    { return std::make_shared<AlwaysPruningStrategy>(); }

    bool should_prune_state(const tyr::planning::StateBuilderView<Kind>&) override { return true; }
};

template<TaskKind Kind>
class AlwaysSuccessorPruningStrategy final : public tyr::planning::PruningStrategy<Kind>
{
public:
    [[nodiscard]] tyr::planning::PruningStrategyPtr<Kind> make_worker(urd::index<tyr::planning::Worker>) const override
    { return std::make_shared<AlwaysSuccessorPruningStrategy>(); }

    bool should_prune_successor_state(const tyr::planning::StateBuilderView<Kind>&, const tyr::planning::StateBuilderView<Kind>&, bool) override
    { return true; }
};

template<TaskKind Kind>
class AlwaysGoalStrategy final : public tyr::planning::GoalStrategy<Kind>
{
public:
    [[nodiscard]] tyr::planning::GoalStrategyPtr<Kind> make_worker(urd::index<tyr::planning::Worker>) const override
    { return std::make_shared<AlwaysGoalStrategy>(); }

    bool is_static_goal_satisfied(const tyr::planning::Task<Kind>&) override { return true; }

    bool is_dynamic_goal_satisfied(const tyr::planning::StateBuilderView<Kind>&, const tyr::planning::StateBuilderView<Kind>&) override { return true; }
};

template<TaskKind Kind>
class StaticallyUnsatisfiedGoalStrategy final : public tyr::planning::GoalStrategy<Kind>
{
public:
    [[nodiscard]] tyr::planning::GoalStrategyPtr<Kind> make_worker(urd::index<tyr::planning::Worker>) const override
    { return std::make_shared<StaticallyUnsatisfiedGoalStrategy>(); }

    bool is_static_goal_satisfied(const tyr::planning::Task<Kind>&) override { return false; }

    bool is_dynamic_goal_satisfied(const tyr::planning::StateBuilderView<Kind>&, const tyr::planning::StateBuilderView<Kind>&) override { return false; }
};

template<TaskKind Kind>
class NonRootGoalStrategy final : public tyr::planning::GoalStrategy<Kind>
{
public:
    [[nodiscard]] tyr::planning::GoalStrategyPtr<Kind> make_worker(urd::index<tyr::planning::Worker>) const override
    { return std::make_shared<NonRootGoalStrategy>(); }

    bool is_static_goal_satisfied(const tyr::planning::Task<Kind>&) override { return true; }

    bool is_dynamic_goal_satisfied(const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& seed_state,
                                   const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& state) override
    { return seed_state.pack().index() != state.pack().index(); }
};

template<TaskKind Kind>
class SeedRecordingGoalStrategy final : public tyr::planning::GoalStrategy<Kind>
{
    // A seed is identified as its state packed: its index and its repository.
    using SeedIdentity = tyr::planning::StateView<Kind>;

    struct Observations
    {
        explicit Observations(SeedIdentity expected_seed_) : expected_seed(std::move(expected_seed_)) {}

        SeedIdentity expected_seed;
        std::optional<SeedIdentity> root_seed;
        std::optional<SeedIdentity> successor_seed;
        size_t num_root_checks { 0 };
        size_t num_successor_checks { 0 };
    };

public:
    SeedRecordingGoalStrategy(const tyr::planning::Task<Kind>& task, SeedIdentity expected_seed) :
        m_goal(task.task().goal()),
        m_observations(std::make_shared<Observations>(std::move(expected_seed)))
    {
    }

    [[nodiscard]] tyr::planning::GoalStrategyPtr<Kind> make_worker(urd::index<tyr::planning::Worker>) const override
    { return tyr::planning::GoalStrategyPtr<Kind>(new SeedRecordingGoalStrategy(m_goal, m_observations)); }

    bool is_static_goal_satisfied(const tyr::planning::Task<Kind>& task) override
    { return tyr::planning::is_statically_applicable(m_goal, task.static_state()); }

    bool is_dynamic_goal_satisfied(const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& seed_state,
                                   const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& state) override
    { return record(seed_state, state); }

    [[nodiscard]] bool observed_expected_seeds() const
    {
        return m_observations->root_seed && *m_observations->root_seed == m_observations->expected_seed && m_observations->successor_seed
               && *m_observations->successor_seed == m_observations->expected_seed;
    }

    [[nodiscard]] size_t get_num_root_checks() const noexcept { return m_observations->num_root_checks; }

    [[nodiscard]] size_t get_num_successor_checks() const noexcept { return m_observations->num_successor_checks; }

private:
    template<typename V>
    bool record(const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& seed_state, const V& state)
    {
        const auto context = tyr::planning::StateContext<Kind>(*seed_state.context().task(), state);
        const auto is_goal = tyr::planning::is_dynamically_applicable(m_goal, context);
        if (is_goal)
        {
            m_observations->successor_seed = seed_state.pack();
            ++m_observations->num_successor_checks;
        }
        else
        {
            m_observations->root_seed = seed_state.pack();
            ++m_observations->num_root_checks;
        }
        return is_goal;
    }

    SeedRecordingGoalStrategy(formalism::ConjunctiveConditionView<GroundTag> goal, std::shared_ptr<Observations> observations) :
        m_goal(goal),
        m_observations(std::move(observations))
    {
    }

    formalism::ConjunctiveConditionView<GroundTag> m_goal;
    std::shared_ptr<Observations> m_observations;
};

template<typename Callback>
void for_each_execution_mode(Callback callback)
{
    callback(size_t { 1 }, false);
    callback(size_t { 2 }, false);
    callback(size_t { 2 }, true);
}

template<TaskKind Kind>
void expect_astar_goal_precedes_heuristic(const tyr::planning::TaskPtr<Kind>& task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            auto context = make_search_context(task, concurrent);
            auto heuristic = GoalAsDeadEndHeuristic<Kind>(task);
            auto options = tyr::planning::astar_eager::Options<Kind> {};
            options.num_search_workers = num_workers;
            options.state_ownership = context.ownership;

            const auto result = tyr::planning::astar_eager::find_solution(*context.environment, heuristic, options);
            ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
            ASSERT_TRUE(result.plan);
            EXPECT_EQ(result.plan->length(), 1);
        });
}

template<TaskKind Kind>
void expect_sequential_astar_root_layer_statistics(const tyr::planning::TaskPtr<Kind>& task)
{
    auto context = make_search_context(task);
    auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
    auto event_handler = std::make_shared<RecordingAStarLayerEventHandler<Kind>>();
    auto options = tyr::planning::astar_eager::Options<Kind> {};
    options.event_handler = event_handler;

    const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);

    ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
    ASSERT_TRUE(result.plan);
    EXPECT_EQ(result.plan.value().length(), 3);
    ASSERT_EQ(event_handler->snapshots.size(), 3);

    const auto expanded = urd::Store<urd::sequence<uint64_t>> { 1, 3, 4 };
    const auto generated_successors = urd::Store<urd::sequence<uint64_t>> { 2, 3, 4 };
    const auto generated_candidates = urd::Store<urd::sequence<uint64_t>> { 2, 4, 5 };
    for (size_t i = 0; i < event_handler->snapshots.size(); ++i)
    {
        const auto& [f_value, statistics] = event_handler->snapshots[i];
        EXPECT_EQ(f_value, i);
        EXPECT_EQ(statistics.num_expanded(), expanded[i]);
        EXPECT_EQ(statistics.num_generated_successors(), generated_successors[i]);
        EXPECT_EQ(statistics.num_generated_candidates(), generated_candidates[i]);
        EXPECT_EQ(statistics.num_deadends(), 0);
        EXPECT_EQ(statistics.num_pruned(), 0);
    }
}

template<TaskKind Kind>
void expect_astar_duplicate_pruning_preserves_open_state(const tyr::planning::TaskPtr<Kind>& task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            auto context = make_search_context(task, concurrent);
            auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
            auto options = tyr::planning::astar_eager::Options<Kind> {};
            options.num_search_workers = num_workers;
            options.state_ownership = context.ownership;

            options.pruning_strategy = std::make_shared<DuplicatePruningStrategy<Kind>>();

            const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);
            ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
            ASSERT_TRUE(result.plan);
            EXPECT_EQ(result.plan->length(), 3);
        });
}

template<TaskKind Kind>
void expect_astar_pruned_improvement_preserves_existing_state(const tyr::planning::TaskPtr<Kind>& task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            auto context = make_search_context(task, concurrent);
            auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
            auto options = tyr::planning::astar_eager::Options<Kind> {};
            options.num_search_workers = num_workers;
            options.state_ownership = context.ownership;

            options.pruning_strategy = std::make_shared<DuplicatePruningStrategy<Kind>>();

            const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);
            ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
            ASSERT_TRUE(result.plan);
            EXPECT_EQ(result.plan->cost(), 101);
        });
}

template<TaskKind Kind>
void expect_one_step_goal_result(const tyr::planning::SearchResult<Kind>& result)
{
    ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
    ASSERT_TRUE(result.plan);
    EXPECT_EQ(result.plan.value().length(), 1);
    EXPECT_EQ(result.statistics.num_generated_successors(), 1);
    EXPECT_EQ(result.statistics.num_pruned(), 0);
}

template<TaskKind Kind>
void expect_goals_bypass_successor_pruning(const tyr::planning::TaskPtr<Kind>& task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
                auto options = tyr::planning::astar_eager::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                options.pruning_strategy = std::make_shared<AlwaysSuccessorPruningStrategy<Kind>>();
                expect_one_step_goal_result(tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options));
            }
            {
                auto context = make_search_context(task, concurrent);
                auto options = tyr::planning::brfs::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                options.pruning_strategy = std::make_shared<AlwaysSuccessorPruningStrategy<Kind>>();
                expect_one_step_goal_result(tyr::planning::brfs::find_solution(*context.environment, options));
            }
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
                auto options = tyr::planning::gbfs_lazy::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                options.pruning_strategy = std::make_shared<AlwaysSuccessorPruningStrategy<Kind>>();
                expect_one_step_goal_result(tyr::planning::gbfs_lazy::find_solution(*context.environment, *heuristic, options));
            }
        });
}

template<TaskKind Kind>
void expect_iw_goal_bypasses_novelty_pruning(const tyr::planning::TaskPtr<Kind>& task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            auto context = make_search_context(task, concurrent);
            auto brfs_options = tyr::planning::brfs::Options<Kind> {};
            brfs_options.num_search_workers = num_workers;
            brfs_options.state_ownership = context.ownership;
            auto solver = tyr::planning::brfs::Solver<Kind> { context.environment, std::move(brfs_options) };
            auto event_handler = tyr::planning::iw::DefaultEventHandler<Kind>::create();
            auto options = tyr::planning::iw::Options<Kind> {};
            options.event_handler = event_handler;

            const auto result = tyr::planning::iw::find_solution(solver, 1, options);
            ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
            ASSERT_TRUE(result.plan);
            EXPECT_EQ(result.plan->length(), 3);
            const auto solution_arity = event_handler->statistics().solution_arity();
            ASSERT_TRUE(solution_arity);
            EXPECT_EQ(*solution_arity, 1);
        });
}

template<TaskKind Kind>
void expect_parallel_goal_workers_receive_caller_seed(const tyr::planning::TaskPtr<Kind>& task)
{
    for (const auto concurrent : { false, true })
    {
        auto caller = make_search_context(task, concurrent);
        auto foreign = make_search_context(task);
        const auto foreign_start = tyr::tests::owned_initial_node(*foreign.repository, *foreign.axiom_evaluator);
        const auto normalized_start = caller.repository->share(caller.repository->insert(tyr::tests::built_state(foreign_start)));
        ASSERT_NE(normalized_start.pack(), tyr::tests::built_state(foreign_start).pack());

        auto goal_strategy = std::make_shared<SeedRecordingGoalStrategy<Kind>>(*task, normalized_start.pack());
        auto options = tyr::planning::brfs::Options<Kind> {};
        options.start_node = tyr::tests::packed<Kind>(foreign_start);
        options.goal_strategy = goal_strategy;
        options.num_search_workers = 2;
        options.state_ownership = caller.ownership;

        const auto result = tyr::planning::brfs::find_solution(*caller.environment, options);
        ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
        EXPECT_TRUE(goal_strategy->observed_expected_seeds());
        EXPECT_EQ(goal_strategy->get_num_root_checks(), 1);
        EXPECT_EQ(goal_strategy->get_num_successor_checks(), 1);
    }
}

template<TaskKind Kind>
void expect_root_inclusive_state_limits(const tyr::planning::TaskPtr<Kind>& task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            const auto solve = [&](std::optional<ygg::uint_t> limit, tyr::planning::GoalStrategyPtr<Kind> goal_strategy = nullptr)
            {
                auto context = make_search_context(task, concurrent);
                auto options = tyr::planning::brfs::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                options.search_budget.max_num_states = limit;
                options.goal_strategy = std::move(goal_strategy);
                // The result's states borrow the local repository: only its status leaves.
                return tyr::planning::brfs::find_solution(*context.environment, options).status;
            };

            EXPECT_EQ(solve(0), tyr::planning::SearchStatus::OUT_OF_STATES);
            EXPECT_EQ(solve(1), tyr::planning::SearchStatus::OUT_OF_STATES);
            EXPECT_EQ(solve(2), tyr::planning::SearchStatus::SOLVED);
            EXPECT_EQ(solve(std::nullopt), tyr::planning::SearchStatus::SOLVED);
            EXPECT_EQ(solve(0, std::make_shared<AlwaysGoalStrategy<Kind>>()), tyr::planning::SearchStatus::SOLVED);
        });

    auto context = make_search_context(task);
    const auto initial = tyr::tests::owned_initial_node(*context.repository, *context.axiom_evaluator);
    auto successors = tyr::tests::get_labeled_successor_nodes(*context.successor_generator, initial, {}, *context.repository, *context.axiom_evaluator);
    ASSERT_EQ(successors.size(), 1);
    auto options = tyr::planning::brfs::Options<Kind> {};
    options.search_budget.max_num_states = 2;
    EXPECT_EQ(tyr::planning::brfs::find_solution(*context.environment, options).status, tyr::planning::SearchStatus::SOLVED);
}

template<TaskKind Kind>
void expect_foreign_start_handling(const tyr::planning::TaskPtr<Kind>& task, const tyr::planning::TaskPtr<Kind>& other_task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            auto caller = make_search_context(task, concurrent);
            auto foreign = make_search_context(task);
            auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
            auto options = tyr::planning::astar_eager::Options<Kind> {};
            options.start_node = tyr::tests::packed_initial_node(*foreign.repository, *foreign.axiom_evaluator, 7);
            options.num_search_workers = num_workers;
            options.state_ownership = caller.ownership;

            const auto result = tyr::planning::astar_eager::find_solution(*caller.environment, *heuristic, options);
            ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
            ASSERT_TRUE(result.plan);
            EXPECT_EQ(&result.plan->start_node().context(), caller.repository.get());
            EXPECT_EQ(result.plan->start_node().metric(), 7);

            options.goal_strategy = std::make_shared<AlwaysGoalStrategy<Kind>>();
            const auto immediate_result = tyr::planning::astar_eager::find_solution(*caller.environment, *heuristic, options);
            ASSERT_TRUE(immediate_result.plan);
            EXPECT_EQ(&immediate_result.plan->start_node().context(), caller.repository.get());
        });

    auto caller = make_search_context(task);
    auto foreign = make_search_context(other_task);
    auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
    auto options = tyr::planning::astar_eager::Options<Kind> {};
    const auto foreign_start = tyr::tests::owned_initial_node(*foreign.repository, *foreign.axiom_evaluator);
    EXPECT_THROW(caller.repository->insert(tyr::tests::built_state(foreign_start)), std::invalid_argument);
    EXPECT_THROW(tyr::tests::owned_initial_node(*foreign.repository, *caller.axiom_evaluator), std::invalid_argument);
    EXPECT_THROW(tyr::tests::get_applicable_action_bindings(*caller.successor_generator, foreign_start, {}), std::invalid_argument);
    options.start_node = tyr::tests::packed<Kind>(foreign_start);
    EXPECT_THROW(tyr::planning::astar_eager::find_solution(*caller.environment, *heuristic, options), std::invalid_argument);
}

template<TaskKind Kind>
void expect_null_heuristic_worker_is_rejected(const tyr::planning::TaskPtr<Kind>& task)
{
    auto context = make_search_context(task);
    auto heuristic = NullWorkerHeuristic<Kind> {};
    auto options = tyr::planning::astar_eager::Options<Kind> {};
    options.num_search_workers = 2;
    EXPECT_THROW(tyr::planning::astar_eager::find_solution(*context.environment, heuristic, options), std::invalid_argument);
}

template<TaskKind Kind>
void expect_destination_lock_statistics(const tyr::planning::TaskPtr<Kind>& task)
{
    for (const auto concurrent : { false, true })
    {
        for (const auto collect : { false, true })
        {
            auto context = make_search_context(task, concurrent);
            auto options = tyr::planning::brfs::Options<Kind> {};
            options.num_search_workers = 2;
            options.state_ownership = context.ownership;

            options.collect_destination_lock_statistics = collect;

            const auto result = tyr::planning::brfs::find_solution(*context.environment, options);
            ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);

            auto acquisitions = uint64_t { 0 };
            auto wait_time = std::chrono::nanoseconds { 0 };
            auto hold_time = std::chrono::nanoseconds { 0 };
            for (const auto& worker : result.worker_statistics)
            {
                acquisitions += worker.num_destination_lock_acquisitions();
                wait_time += worker.destination_lock_wait_time();
                hold_time += worker.destination_lock_hold_time();
            }

            EXPECT_EQ(acquisitions, result.statistics.num_destination_lock_acquisitions());
            EXPECT_EQ(wait_time, result.statistics.destination_lock_wait_time());
            EXPECT_EQ(hold_time, result.statistics.destination_lock_hold_time());
            if (collect)
                EXPECT_GT(acquisitions, 0);
            else
            {
                EXPECT_EQ(acquisitions, 0);
                EXPECT_EQ(wait_time, std::chrono::nanoseconds(0));
                EXPECT_EQ(hold_time, std::chrono::nanoseconds(0));
            }
        }
    }
}

template<TaskKind Kind>
void expect_terminal_roots_skip_heuristic(const tyr::planning::TaskPtr<Kind>& task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            const auto check_astar = [&](auto configure, tyr::planning::SearchStatus expected_status)
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = ThrowingHeuristic<Kind> {};
                auto options = tyr::planning::astar_eager::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                configure(options);

                auto result = tyr::planning::SearchResult<Kind> {};
                ASSERT_NO_THROW(result = tyr::planning::astar_eager::find_solution(*context.environment, heuristic, options));
                EXPECT_EQ(result.status, expected_status);
                EXPECT_EQ(result.statistics.num_registered_states(), 1);
            };
            const auto check_gbfs = [&](auto configure, tyr::planning::SearchStatus expected_status)
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = ThrowingHeuristic<Kind> {};
                auto options = tyr::planning::gbfs_lazy::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                configure(options);

                auto result = tyr::planning::SearchResult<Kind> {};
                ASSERT_NO_THROW(result = tyr::planning::gbfs_lazy::find_solution(*context.environment, heuristic, options));
                EXPECT_EQ(result.status, expected_status);
                EXPECT_EQ(result.statistics.num_registered_states(), 1);
            };

            const auto dynamic_goal = [](auto& options) { options.goal_strategy = std::make_shared<AlwaysGoalStrategy<Kind>>(); };
            const auto static_failure = [](auto& options) { options.goal_strategy = std::make_shared<StaticallyUnsatisfiedGoalStrategy<Kind>>(); };
            const auto no_capacity = [](auto& options) { options.search_budget.max_num_states = 0; };
            const auto root_pruned = [](auto& options) { options.pruning_strategy = std::make_shared<AlwaysPruningStrategy<Kind>>(); };

            check_astar(dynamic_goal, tyr::planning::SearchStatus::SOLVED);
            check_astar(static_failure, tyr::planning::SearchStatus::UNSOLVABLE);
            check_astar(no_capacity, tyr::planning::SearchStatus::OUT_OF_STATES);
            check_astar(root_pruned, tyr::planning::SearchStatus::EXHAUSTED);
            check_gbfs(dynamic_goal, tyr::planning::SearchStatus::SOLVED);
            check_gbfs(static_failure, tyr::planning::SearchStatus::UNSOLVABLE);
            check_gbfs(no_capacity, tyr::planning::SearchStatus::OUT_OF_STATES);
            check_gbfs(root_pruned, tyr::planning::SearchStatus::EXHAUSTED);
        });
}

template<TaskKind Kind>
void expect_non_finite_start_metrics_are_rejected(const tyr::planning::TaskPtr<Kind>& task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            for (const auto metric : { std::numeric_limits<ygg::float_t>::quiet_NaN(), std::numeric_limits<ygg::float_t>::infinity() })
            {
                {
                    auto context = make_search_context(task, concurrent);
                    auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
                    auto options = tyr::planning::astar_eager::Options<Kind> {};
                    options.start_node = tyr::tests::packed_initial_node(*context.repository, *context.axiom_evaluator, metric);
                    options.num_search_workers = num_workers;
                    options.state_ownership = context.ownership;

                    options.goal_strategy = std::make_shared<AlwaysGoalStrategy<Kind>>();
                    EXPECT_THROW(tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options), std::runtime_error);
                }
                {
                    auto context = make_search_context(task, concurrent);
                    auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
                    auto options = tyr::planning::gbfs_lazy::Options<Kind> {};
                    options.start_node = tyr::tests::packed_initial_node(*context.repository, *context.axiom_evaluator, metric);
                    options.num_search_workers = num_workers;
                    options.state_ownership = context.ownership;

                    options.goal_strategy = std::make_shared<AlwaysGoalStrategy<Kind>>();
                    EXPECT_THROW(tyr::planning::gbfs_lazy::find_solution(*context.environment, *heuristic, options), std::runtime_error);
                }
                {
                    auto context = make_search_context(task, concurrent);
                    auto options = tyr::planning::brfs::Options<Kind> {};
                    options.start_node = tyr::tests::packed_initial_node(*context.repository, *context.axiom_evaluator, metric);
                    options.num_search_workers = num_workers;
                    options.state_ownership = context.ownership;

                    options.goal_strategy = std::make_shared<AlwaysGoalStrategy<Kind>>();
                    EXPECT_THROW(tyr::planning::brfs::find_solution(*context.environment, options), std::runtime_error);
                }
            }
        });
}

template<TaskKind Kind>
void expect_dead_end_statistics(const tyr::planning::TaskPtr<Kind>& task)
{
    const auto expect_one_dead_end = [](const tyr::planning::SearchResult<Kind>& result)
    {
        EXPECT_EQ(result.statistics.num_deadends(), 1);
        auto worker_total = uint64_t { 0 };
        for (const auto& statistics : result.worker_statistics)
            worker_total += statistics.num_deadends();
        EXPECT_EQ(worker_total, 1);
    };

    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = InfiniteHeuristic<Kind> {};
                auto options = tyr::planning::astar_eager::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                options.goal_strategy = tyr::planning::ExhaustiveGoalStrategy<Kind>::create();
                const auto result = tyr::planning::astar_eager::find_solution(*context.environment, heuristic, options);
                EXPECT_EQ(result.status, tyr::planning::SearchStatus::UNSOLVABLE);
                expect_one_dead_end(result);
            }
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = InfiniteHeuristic<Kind> {};
                auto options = tyr::planning::gbfs_lazy::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                options.goal_strategy = tyr::planning::ExhaustiveGoalStrategy<Kind>::create();
                const auto result = tyr::planning::gbfs_lazy::find_solution(*context.environment, heuristic, options);
                EXPECT_EQ(result.status, tyr::planning::SearchStatus::UNSOLVABLE);
                expect_one_dead_end(result);
            }
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = GoalAsDeadEndHeuristic<Kind>(task);
                auto options = tyr::planning::astar_eager::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                options.goal_strategy = tyr::planning::ExhaustiveGoalStrategy<Kind>::create();
                const auto result = tyr::planning::astar_eager::find_solution(*context.environment, heuristic, options);
                EXPECT_EQ(result.status, tyr::planning::SearchStatus::EXHAUSTED);
                expect_one_dead_end(result);
            }
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = GoalAsDeadEndHeuristic<Kind>(task);
                auto options = tyr::planning::gbfs_lazy::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;

                options.goal_strategy = tyr::planning::ExhaustiveGoalStrategy<Kind>::create();
                const auto result = tyr::planning::gbfs_lazy::find_solution(*context.environment, heuristic, options);
                EXPECT_EQ(result.status, tyr::planning::SearchStatus::EXHAUSTED);
                expect_one_dead_end(result);
            }
        });
}

template<TaskKind Kind>
void expect_sequential_expansion_stops_materializing_after_goal(const tyr::planning::TaskPtr<Kind>& task)
{
    auto context = make_search_context(task);
    auto options = tyr::planning::brfs::Options<Kind> {};
    options.goal_strategy = std::make_shared<NonRootGoalStrategy<Kind>>();

    const auto result = tyr::planning::brfs::find_solution(*context.environment, options);
    ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
    ASSERT_TRUE(result.plan);
    EXPECT_EQ(result.plan.value().length(), 1);
    EXPECT_EQ(result.statistics.num_registered_states(), 2);
}

template<TaskKind Kind>
void expect_parallel_lazy_heuristic_exceptions_propagate(const tyr::planning::TaskPtr<Kind>& task)
{
    for (const auto concurrent : { false, true })
    {
        auto context = make_search_context(task, concurrent);
        auto heuristic = GoalAsThrowingHeuristic<Kind>(task);
        auto options = tyr::planning::gbfs_lazy::Options<Kind> {};
        options.num_search_workers = 2;
        options.state_ownership = context.ownership;

        options.goal_strategy = tyr::planning::ExhaustiveGoalStrategy<Kind>::create();
        EXPECT_THROW(tyr::planning::gbfs_lazy::find_solution(*context.environment, heuristic, options), std::runtime_error);
    }
}

template<TaskKind Kind>
void expect_pending_astar_improvement_is_coalesced(const tyr::planning::TaskPtr<Kind>& task)
{
    auto probe = make_search_context(task);
    const auto start = tyr::tests::owned_initial_node(*probe.repository, *probe.axiom_evaluator);
    auto expensive = std::optional<tyr::planning::NodeBuilderView<Kind>> {};
    auto cheap = std::optional<tyr::planning::NodeBuilderView<Kind>> {};
    const auto start_successors = tyr::tests::get_labeled_successor_nodes(*probe.successor_generator, start, {}, *probe.repository, *probe.axiom_evaluator);
    for (const auto& successor : start_successors)
    {
        if (is_at_location(tyr::tests::built_state(successor.node()), *task->repository(), "expensive"))
            expensive = urd::built_view(successor.node());
        else if (is_at_location(tyr::tests::built_state(successor.node()), *task->repository(), "cheap"))
            cheap = urd::built_view(successor.node());
    }
    ASSERT_TRUE(expensive);
    ASSERT_TRUE(cheap);
    const auto cheap_successors =
        tyr::tests::get_labeled_successor_nodes(*probe.successor_generator, cheap.value(), {}, *probe.repository, *probe.axiom_evaluator);
    const auto cheap_wait = std::ranges::find_if(cheap_successors,
                                                 [&](const auto& successor)
                                                 { return is_at_location(tyr::tests::built_state(successor.node()), *task->repository(), "cheap-wait"); });
    ASSERT_NE(cheap_wait, cheap_successors.end());

    auto seed = std::optional<uint64_t> {};
    for (uint64_t candidate = 0; candidate < 1024 && !seed; ++candidate)
    {
        auto hash = tyr::planning::DistHash<Kind, tyr::planning::RandomDistHashTag>(candidate);
        hash.initialize(tyr::tests::built_state(start));
        const auto expensive_owner = hash.owner(tyr::tests::built_state(expensive.value()), 3);
        const auto cheap_owner = hash.owner(tyr::tests::built_state(cheap.value()), 3);
        if (expensive_owner != cheap_owner && hash.owner(tyr::tests::built_state(cheap_wait->node()), 3) == cheap_owner)
            seed = candidate;
    }
    ASSERT_TRUE(seed);

    auto context = make_search_context(task);
    auto gate = std::make_shared<AStarHeuristicGate>();
    auto heuristic = GatedLocationHeuristic<Kind>(task, gate, "merge", "cheap-wait");
    auto options = tyr::planning::astar_eager::Options<Kind> {};
    options.event_handler = std::make_shared<ReleasingAStarEventHandler<Kind>>(gate, tyr::planning::TransitionOutcome::RELAXED);
    options.num_search_workers = 3;
    options.dist_hash_mode = tyr::planning::DistHashMode::RANDOM;
    options.layer_synchronization = tyr::planning::astar_eager::LayerSynchronization::NONE;
    options.random_seed = seed.value();

    const auto result = tyr::planning::astar_eager::find_solution(*context.environment, heuristic, options);

    ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
    ASSERT_TRUE(result.plan);
    EXPECT_EQ(result.plan.value().cost(), 4);
    EXPECT_EQ(result.plan.value().length(), 4);
    EXPECT_TRUE(gate->transition_seen.load(std::memory_order_relaxed));
    EXPECT_EQ(gate->num_target_evaluations.load(std::memory_order_relaxed), 1);
}

template<TaskKind Kind>
void expect_parallel_astar_heuristic_exceptions_propagate(const tyr::planning::TaskPtr<Kind>& task)
{
    for (const auto mode : { tyr::planning::astar_eager::LayerSynchronization::BARRIER, tyr::planning::astar_eager::LayerSynchronization::NONE })
    {
        auto context = make_search_context(task, true);
        auto heuristic = LocationThrowingHeuristic<Kind>(task, "left");
        auto options = tyr::planning::astar_eager::Options<Kind> {};
        options.num_search_workers = 2;
        options.state_ownership = context.ownership;
        options.layer_synchronization = mode;

        EXPECT_THROW(tyr::planning::astar_eager::find_solution(*context.environment, heuristic, options), std::runtime_error);
    }
}

TEST(TyrPlanningSearchEngineTest, ChecksGoalsBeforeHeuristics)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_astar_goal_precedes_heuristic(tasks.ground);
    expect_astar_goal_precedes_heuristic(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, SequentialAStarReportsRootLayerStatisticsWithoutWorkerHandler)
{
    const auto tasks = parse_tasks("parallel_search_diamond.pddl");
    expect_sequential_astar_root_layer_statistics(tasks.ground);
    expect_sequential_astar_root_layer_statistics(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, PrunedDuplicatesDoNotCloseAcceptedAStarStates)
{
    const auto tasks = parse_tasks("parallel_search_diamond.pddl");
    expect_astar_duplicate_pruning_preserves_open_state(tasks.ground);
    expect_astar_duplicate_pruning_preserves_open_state(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, DuplicateDetectionPrecedesParallelAStarHeuristicEvaluation)
{
    const auto fixture_root = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/algorithms";
    const auto task = tyr::planning::Task<LiftedTag>::create(
        make_test_parser(fixture_root / "parallel_search_edge_cases_domain.pddl").parse_task(fixture_root / "parallel_search_diamond.pddl"));
    auto probe = make_search_context(task);
    const auto start = tyr::tests::owned_initial_node(*probe.repository, *probe.axiom_evaluator);
    const auto successors = tyr::tests::get_labeled_successor_nodes(*probe.successor_generator, start, {}, *probe.repository, *probe.axiom_evaluator);
    ASSERT_EQ(successors.size(), 2);

    auto seed = std::optional<uint64_t> {};
    for (uint64_t candidate = 0; candidate < 1024 && !seed; ++candidate)
    {
        auto hash = tyr::planning::DistHash<LiftedTag, tyr::planning::RandomDistHashTag>(candidate);
        hash.initialize(tyr::tests::built_state(start));
        if (hash.owner(tyr::tests::built_state(successors.front().node()), 3) != hash.owner(tyr::tests::built_state(successors.back().node()), 3))
            seed = candidate;
    }
    ASSERT_TRUE(seed);

    for (const auto concurrent : { false, true })
    {
        auto context = make_search_context(task, concurrent);
        auto gate = std::make_shared<AStarHeuristicGate>();
        auto heuristic = GatedLocationHeuristic<LiftedTag>(task, gate, "merge");
        auto options = tyr::planning::astar_eager::Options<LiftedTag> {};
        options.event_handler = std::make_shared<ReleasingAStarEventHandler<LiftedTag>>(gate, tyr::planning::TransitionOutcome::DUPLICATE);
        options.num_search_workers = concurrent ? 2 : 3;
        options.state_ownership = context.ownership;
        options.collect_destination_lock_statistics = true;
        options.random_seed = seed.value();

        const auto result = tyr::planning::astar_eager::find_solution(*context.environment, heuristic, options);

        ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
        EXPECT_EQ(result.statistics.num_generated_candidates(), 5);
        EXPECT_EQ(result.statistics.num_destination_lock_acquisitions(), 8);
        EXPECT_TRUE(gate->transition_seen.load(std::memory_order_relaxed));
        EXPECT_EQ(gate->num_evaluations.load(std::memory_order_relaxed), 4);
        EXPECT_EQ(gate->num_target_evaluations.load(std::memory_order_relaxed), 1);
    }
}

TEST(TyrPlanningSearchEngineTest, ParallelAStarCoalescesBetterPathsWhileHeuristicIsPending)
{
    const auto tasks = parse_transport_tasks("parallel_astar_pending_improvement.pddl");
    expect_pending_astar_improvement_is_coalesced(tasks.ground);
    expect_pending_astar_improvement_is_coalesced(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, ParallelAStarUnlockedHeuristicExceptionsPropagateWithoutDeadlock)
{
    const auto tasks = parse_tasks("parallel_search_diamond.pddl");
    expect_parallel_astar_heuristic_exceptions_propagate(tasks.ground);
    expect_parallel_astar_heuristic_exceptions_propagate(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, PrunedImprovementsDoNotOverwriteAcceptedAStarStates)
{
    const auto tasks = parse_pruned_improvement_tasks();
    expect_astar_pruned_improvement_preserves_existing_state(tasks.ground);
    expect_astar_pruned_improvement_preserves_existing_state(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, GoalsBypassSuccessorPruning)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_goals_bypass_successor_pruning(tasks.ground);
    expect_goals_bypass_successor_pruning(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, IwGoalsBypassNoveltyPruning)
{
    const auto tasks = parse_tasks("iw_goal_before_novelty_domain.pddl", "iw_goal_before_novelty_problem.pddl");
    expect_iw_goal_bypasses_novelty_pruning(tasks.ground);
    expect_iw_goal_bypasses_novelty_pruning(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, ParallelGoalWorkersReceiveCallerNormalizedSeed)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_parallel_goal_workers_receive_caller_seed(tasks.ground);
    expect_parallel_goal_workers_receive_caller_seed(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, StateLimitsAreRootInclusiveAndSolveLocal)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_root_inclusive_state_limits(tasks.ground);
    expect_root_inclusive_state_limits(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, MaterializesCompatibleForeignStartsAndRejectsDifferentTasks)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    const auto other_tasks = parse_tasks("parallel_search_simple.pddl");
    expect_foreign_start_handling(tasks.ground, other_tasks.ground);
    expect_foreign_start_handling(tasks.lifted, other_tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, RejectsNullParallelHeuristicWorkers)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_null_heuristic_worker_is_rejected(tasks.ground);
    expect_null_heuristic_worker_is_rejected(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, SecondarySearchWorkersInheritPrototypeInnerConcurrency)
{
    const auto task = parse_tasks("parallel_search_simple.pddl").lifted;
    auto context = make_search_context(task, false, 2);
    auto worker_threads = urd::Store<urd::sequence<size_t>> {};
    auto heuristic = WorkerContextRecordingHeuristic<LiftedTag>(worker_threads);
    auto options = tyr::planning::gbfs_lazy::Options<LiftedTag> {};
    options.num_search_workers = 2;

    const auto result = tyr::planning::gbfs_lazy::find_solution(*context.environment, heuristic, options);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
    EXPECT_EQ(worker_threads, (urd::Store<urd::sequence<size_t>> { 2 }));
}

TEST(TyrPlanningSearchEngineTest, HashDistributedPolicyUsesOwnerRepositoriesWithAConcurrentCaller)
{
    using Policy = tyr::planning::detail::EagerAStarPolicy<GroundTag, tyr::planning::ParallelSearch>;
    using Distribution = tyr::planning::detail::HashDistributedStatePolicy<GroundTag, tyr::planning::RandomDistHashTag>;
    using Execution = tyr::planning::detail::ParallelExecutionPolicy<GroundTag, Policy, Distribution>;
    const auto task = parse_tasks("parallel_search_simple.pddl").ground;
    auto context = make_search_context(task, true);
    auto heuristic = tyr::planning::BlindHeuristic<GroundTag> {};
    auto options = tyr::planning::astar_eager::Options<GroundTag> {};
    options.num_search_workers = 2;
    options.state_ownership = context.ownership;

    const auto result = tyr::planning::detail::SearchEngine<GroundTag, Policy, Execution>::find_solution(*context.environment, heuristic, options);

    ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
    ASSERT_TRUE(result.plan);
    EXPECT_EQ(result.plan.value().length(), 1);
}

TEST(TyrPlanningSearchEngineTest, QueuedPreferredBoostAffectsTheNextPop)
{
    auto heuristic = tyr::planning::BlindHeuristic<GroundTag> {};
    auto options = tyr::planning::gbfs_lazy::Options<GroundTag> {};
    auto policy = tyr::planning::detail::LazyGBFSPolicy<GroundTag, tyr::planning::SequentialSearch>(heuristic, options);
    const auto first_preferred = urd::index<tyr::planning::State<GroundTag>>(0);
    const auto second_preferred = urd::index<tyr::planning::State<GroundTag>>(1);
    const auto standard = urd::index<tyr::planning::State<GroundTag>>(2);

    policy.open_successor(first_preferred, 0, 0, tyr::planning::SearchNodeStatus::OPEN, true);
    policy.open_successor(second_preferred, 0, 0, tyr::planning::SearchNodeStatus::OPEN, true);
    policy.open_successor(standard, 0, 0, tyr::planning::SearchNodeStatus::OPEN, false);
    policy.queue_preferred_boost(2);

    EXPECT_EQ(policy.pop().state, first_preferred);
    EXPECT_EQ(policy.pop().state, second_preferred);
    EXPECT_EQ(policy.pop().state, standard);
}

TEST(TyrPlanningSearchEngineTest, ParallelAStarSnapshotExcludesTimedOutWaitersButCallbackDoesNot)
{
    using Policy = tyr::planning::detail::EagerAStarPolicy<GroundTag, tyr::planning::ParallelSearch>;
    using Execution = tyr::planning::detail::ParallelExecutionPolicy<GroundTag, Policy, tyr::planning::detail::SharedStatePolicy<GroundTag>>;

    struct Search
    {
        [[nodiscard]] bool empty() const { return false; }

        [[nodiscard]] ygg::float_t min_priority() const { return 1; }

        [[nodiscard]] size_t num_open_entries() const { return 1; }
    };

    struct Worker
    {
        urd::index<tyr::planning::Worker> index;
        Execution::WorkerState execution;
        Search search;
        tyr::planning::Statistics statistics;
    };

    struct Engine
    {
        std::array<Worker, 2> workers;
        std::binary_semaphore snapshot_started { 0 };
        std::binary_semaphore allow_snapshot { 0 };
        std::counting_semaphore<2> waiter_exited { 0 };
        size_t num_callbacks { 0 };

        [[nodiscard]] size_t num_workers() const { return workers.size(); }

        Worker& worker(urd::index<tyr::planning::Worker> index) { return workers[static_cast<ygg::uint_t>(index.value)]; }

        std::optional<tyr::planning::Statistics> collect_priority_layer_statistics()
        {
            snapshot_started.release();
            allow_snapshot.acquire();
            auto statistics = tyr::planning::Statistics {};
            for (const auto& worker : workers)
                statistics.add(worker.statistics);
            return statistics;
        }

        void on_finish_priority_layer(ygg::float_t priority, const tyr::planning::Statistics& statistics)
        {
            ++num_callbacks;
            EXPECT_EQ(priority, 0);
            EXPECT_TRUE(waiter_exited.try_acquire_for(std::chrono::seconds(2)));
            EXPECT_EQ(statistics.idle_time(), std::chrono::nanoseconds(0));
        }
    } engine;

    for (size_t i = 0; i < engine.num_workers(); ++i)
        engine.workers[i].index = urd::index<tyr::planning::Worker>(static_cast<ygg::uint_t>(i));

    auto execution = Execution(0);
    auto options = tyr::planning::astar_eager::Options<GroundTag> {};
    options.num_search_workers = engine.num_workers();
    options.layer_synchronization = tyr::planning::astar_eager::LayerSynchronization::BARRIER;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    execution.start(deadline, 0, options);
    execution.retain_successor();

    auto threads = urd::Store<urd::sequence<std::jthread>> {};
    for (auto& worker : engine.workers)
    {
        threads.emplace_back(
            [&engine, &execution, &worker]
            {
                execution.wait_for_work(engine, worker);
                worker.statistics.add_idle_time(std::chrono::nanoseconds(1));
                engine.waiter_exited.release();
            });
    }

    EXPECT_TRUE(engine.snapshot_started.try_acquire_for(std::chrono::seconds(2)));
    // A timeout must not let the peer update its idle time until collection has finished.
    EXPECT_FALSE(engine.waiter_exited.try_acquire_until(deadline + std::chrono::milliseconds(50)));
    engine.allow_snapshot.release();
    threads.clear();

    EXPECT_EQ(engine.num_callbacks, 1);
    EXPECT_EQ(execution.status(), tyr::planning::SearchStatus::OUT_OF_TIME);
}

TEST(TyrPlanningSearchEngineTest, LazyGbfsBestHCallbackReleasesTheWorkerLock)
{
    using Policy = tyr::planning::detail::LazyGBFSPolicy<GroundTag, tyr::planning::ParallelSearch>;
    using Execution = tyr::planning::detail::ParallelExecutionPolicy<GroundTag, Policy, tyr::planning::detail::SharedStatePolicy<GroundTag>>;

    struct Worker
    {
        Execution::WorkerState execution;
    } worker;

    struct Handler
    {
        std::mutex* worker_mutex = nullptr;
        bool called { false };

        void on_new_best_h_value(ygg::float_t h_value)
        {
            called = true;
            EXPECT_EQ(h_value, 0);
            auto unlocked = false;
            auto receiver = std::thread(
                [&]
                {
                    auto lock = std::unique_lock(*worker_mutex, std::try_to_lock);
                    unlocked = lock.owns_lock();
                });
            receiver.join();
            EXPECT_TRUE(unlocked);
        }
    } handler { &worker.execution.mutex };

    const auto task = parse_tasks("parallel_search_simple.pddl").ground;
    auto context = make_search_context(task);
    const auto start = tyr::tests::owned_initial_node(*context.repository, *context.axiom_evaluator);
    auto heuristic = tyr::planning::BlindHeuristic<GroundTag> {};
    auto options = tyr::planning::gbfs_lazy::Options<GroundTag> {};
    auto policy = Policy(heuristic, options);
    auto execution = Execution(0);
    execution.initialize_best_h(1);
    auto& search_node = policy.initialize_start(tyr::tests::built_state(start).pack().index(), start.metric(), 1);
    auto statistics = tyr::planning::Statistics {};

    const auto result =
        execution.with_worker_lock(worker,
                                   [&](auto&& evaluate_unlocked)
                                   {
                                       return policy.prepare_expansion(
                                           Policy::PoppedEntry { tyr::tests::built_state(start).pack().index() },
                                           start,
                                           search_node,
                                           statistics,
                                           evaluate_unlocked,
                                           [&](ygg::float_t h_value, auto&& callback) { return execution.improve_best_h(h_value, [&] { callback(handler); }); },
                                           [](auto&&) {},
                                           [](auto) {});
                                   });

    EXPECT_TRUE(handler.called);
    EXPECT_EQ(result, tyr::planning::detail::ExpansionResult::EXPAND);
    EXPECT_EQ(search_node.status, tyr::planning::SearchNodeStatus::CLOSED);
    EXPECT_EQ(statistics.num_expanded(), 1);
}

TEST(TyrPlanningSearchEngineTest, DestinationLockStatisticsAreOptInAndAggregated)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_destination_lock_statistics(tasks.ground);
    expect_destination_lock_statistics(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, TerminalRootsSkipHeuristicEvaluation)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_terminal_roots_skip_heuristic(tasks.ground);
    expect_terminal_roots_skip_heuristic(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, RejectsNonFiniteStartMetricsBeforeRecognizingGoals)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_non_finite_start_metrics_are_rejected(tasks.ground);
    expect_non_finite_start_metrics_are_rejected(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, CountsEachDeadEndOnce)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_dead_end_statistics(tasks.ground);
    expect_dead_end_statistics(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, SequentialExpansionStopsMaterializingAfterGoal)
{
    const auto tasks = parse_tasks("parallel_search_diamond.pddl");
    expect_sequential_expansion_stops_materializing_after_goal(tasks.ground);
    expect_sequential_expansion_stops_materializing_after_goal(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, ParallelLazyHeuristicExceptionsPropagateWithoutDeadlock)
{
    const auto tasks = parse_tasks("parallel_search_simple.pddl");
    expect_parallel_lazy_heuristic_exceptions_propagate(tasks.ground);
    expect_parallel_lazy_heuristic_exceptions_propagate(tasks.lifted);
}

/// The temporal task of two works that run at once (work-2: minimize total-time; the shortest makespan is 2).
TaskPair parse_temporal_tasks()
{
    const auto fixture_root = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/work";
    return make_task_pair(tyr::planning::Task<LiftedTag>::create(make_test_parser(fixture_root / "domain.pddl").parse_task(fixture_root / "work-2.pddl")));
}

/// Replays `plan` in `context`'s deterministic environment: each label (stored, or a transition of the plan's own) can
/// happen from the node before it and reaches the plan's next state, and the last state satisfies the goal.
template<TaskKind Kind>
void expect_plan_replays(const SearchContext<Kind>& context, const tyr::planning::OwnedPlanBuilderView<tyr::DeterministicTag, Kind>& plan)
{
    ASSERT_EQ(&plan.context(), context.repository.get());
    auto& repository = *context.repository;
    auto node = tyr::tests::packed<Kind>(plan.start_node());
    for (const auto& labeled_node : plan.successors())
    {
        // A plan's transitions are its own: each successor's label, replayed as it reads.
        const auto transition = labeled_node.label();
        const auto source = tyr::tests::unpacked(node);
        auto successor = context.environment->successor(source, transition);
        if (!successor.has_value())
            FAIL() << "a plan's transition has no successor";
        repository.find(*successor);
        context.axiom_evaluator->extend(*successor, repository);
        ASSERT_TRUE(context.successor_generator->applicable(*successor, repository));
        const auto reached = repository.insert(*successor);
        EXPECT_EQ(urd::built(urd::built(reached.node).state).index, tyr::tests::built_state(labeled_node.node()).pack().index());
        node = tyr::tests::packed<Kind>(labeled_node.node());
    }
    auto goal = tyr::planning::ConjunctiveGoalStrategy<Kind>(context.axiom_evaluator);
    EXPECT_TRUE(goal.is_dynamic_goal_satisfied(tyr::tests::built_state(plan.start_node()), tyr::tests::built_state(plan.goal_node())));
}

/// The best-first and breadth-first searches expand a temporal task's states in the deterministic environment: each finds
/// a plan that replays, whose cost is its goal node's metric, the makespan under (minimize (total-time)); the optimal
/// search (A* with the blind heuristic) finds the shortest makespan, 2. IW and SIW reject a temporal task (novelty reads
/// a state's atoms, not its open actions), as do the relaxation heuristics (they read no durative action).
template<TaskKind Kind>
void expect_temporal_search(const tyr::planning::TaskPtr<Kind>& task)
{
    for_each_execution_mode(
        [&](size_t num_workers, bool concurrent)
        {
            SCOPED_TRACE(num_workers);
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
                auto options = tyr::planning::astar_eager::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;
                const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);
                ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
                ASSERT_TRUE(result.plan);
                EXPECT_DOUBLE_EQ(result.plan->cost(), 2);
                EXPECT_DOUBLE_EQ(result.plan->cost(), result.plan->goal_node().metric());
                expect_plan_replays(context, *result.plan);
            }
            // A parallel lazy GBFS rejects a temporal task (its plan reconstruction does not reproduce a temporal transition).
            if (num_workers > 1)
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = tyr::planning::GoalCountHeuristic<Kind>::create(task);
                auto options = tyr::planning::gbfs_lazy::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;
                EXPECT_THROW(static_cast<void>(tyr::planning::gbfs_lazy::find_solution(*context.environment, *heuristic, options)), std::invalid_argument);
            }
            else
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = tyr::planning::GoalCountHeuristic<Kind>::create(task);
                auto options = tyr::planning::gbfs_lazy::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;
                const auto result = tyr::planning::gbfs_lazy::find_solution(*context.environment, *heuristic, options);
                ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
                ASSERT_TRUE(result.plan);
                EXPECT_GE(result.plan->cost(), 2);
                EXPECT_DOUBLE_EQ(result.plan->cost(), result.plan->goal_node().metric());
                expect_plan_replays(context, *result.plan);
            }
            {
                auto context = make_search_context(task, concurrent);
                auto options = tyr::planning::brfs::Options<Kind> {};
                options.num_search_workers = num_workers;
                options.state_ownership = context.ownership;
                const auto result = tyr::planning::brfs::find_solution(*context.environment, options);
                ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
                ASSERT_TRUE(result.plan);
                expect_plan_replays(context, *result.plan);
            }
        });

    {
        auto context = make_search_context(task);
        auto solver = tyr::planning::brfs::Solver<Kind> { context.environment, tyr::planning::brfs::Options<Kind> {} };
        EXPECT_THROW(static_cast<void>(tyr::planning::iw::find_solution(solver, 2, tyr::planning::iw::Options<Kind> {})), std::invalid_argument);
        auto iw_solver = tyr::planning::iw::Solver<Kind> { std::move(solver), 2, tyr::planning::iw::Options<Kind> {} };
        EXPECT_THROW(static_cast<void>(tyr::planning::siw::find_solution(iw_solver, tyr::planning::siw::Options<Kind> {})), std::invalid_argument);
    }

    const auto execution_context = ygg::ExecutionContext::create(1);
    EXPECT_THROW(static_cast<void>(tyr::planning::LMCutHeuristic<Kind>::create(task, execution_context)), std::invalid_argument);
}

TEST(TyrPlanningSearchEngineTest, SearchesTemporalTasks)
{
    const auto tasks = parse_temporal_tasks();
    expect_temporal_search(tasks.ground);
    expect_temporal_search(tasks.lifted);
}

/// A* with the blind heuristic solves `task`, its plan replays, and its cost (its makespan under (minimize (total-time)))
/// is `makespan`.
template<TaskKind Kind>
void expect_solved_with_makespan(const tyr::planning::TaskPtr<Kind>& task, double makespan)
{
    auto context = make_search_context(task);
    auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
    auto options = tyr::planning::astar_eager::Options<Kind> {};
    options.search_budget.max_num_states = 1000;  // a few states each: a regression fails instead of searching on
    const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);
    ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
    ASSERT_TRUE(result.plan.has_value());
    EXPECT_NEAR(result.plan.value().cost(), makespan, 1e-9);
    expect_plan_replays(context, result.plan.value());
}

/// Moving takes one time unit. The route closes at 0.5 and reopens at 5. The reverse route opens after the plan ends.
TEST(TyrPlanningSearchEngineTest, SearchAndReplayRespectTimedLiteralsThroughPlanEnd)
{
    auto parser = make_test_parser(task_fixture("timed-mutex/domain.pddl"));
    const auto tasks = make_task_pair(tyr::planning::Task<LiftedTag>::create(parser.parse_task(task_fixture("timed-mutex/timed-mutex-2.pddl"))));
    const auto solve = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task)
    {
        expect_solved_with_makespan(task, 6);
        for_each_execution_mode(
            [&](size_t workers, bool concurrent)
            {
                auto context = make_search_context(task, concurrent);
                auto options = tyr::planning::brfs::Options<Kind> {};
                options.num_search_workers = workers;
                options.state_ownership = context.ownership;
                options.search_budget.max_num_states = 1000;
                const auto result = tyr::planning::brfs::find_solution(*context.environment, options);
                ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
                ASSERT_TRUE(result.plan);
                ASSERT_EQ(result.plan->times().size(), 4);
                EXPECT_NEAR(result.plan->times().back(), 6, 1e-9);

                using Label = tyr::planning::TransitionVariantChildView<Kind>;
                auto labels = urd::Store<urd::sequence<Label>> {};
                for (const auto& step : result.plan->successors())
                    labels.push_back(step.label());
                const auto start = urd::built_view(result.plan->start_node());
                const auto transitions = std::span<const Label>(labels);
                const auto replayed = tyr::planning::replay_transitions(*context.environment, start, transitions);
                EXPECT_TRUE(std::ranges::equal(replayed.times, result.plan->times()));
                EXPECT_THROW(static_cast<void>(tyr::planning::replay_transitions(*context.environment, start, transitions.last(2))), std::invalid_argument);
            });
    };
    solve(tasks.ground);
    solve(tasks.lifted);
}

/// Strict duration bounds (< and >, and != split into both by loki): each task is solved, its plan replays, and its
/// makespan lies strictly inside the open bounds (a strict lower bound passed by epsilon).
TEST(TyrPlanningSearchEngineTest, SolvesTasksWithStrictDurationBounds)
{
    const auto fixture_root = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/strict_duration";
    for (const auto& [name, makespan] : { std::pair<std::string, double> { "greater", 5 + tyr::planning::temporal_epsilon },
                                          std::pair<std::string, double> { "less", 2 },
                                          std::pair<std::string, double> { "not_equal", 3 + tyr::planning::temporal_epsilon } })
    {
        SCOPED_TRACE(name);
        const auto tasks = make_task_pair(tyr::planning::Task<LiftedTag>::create(
            make_test_parser(fixture_root / ("domain_" + name + ".pddl")).parse_task(fixture_root / (name + "-1.pddl"))));
        expect_solved_with_makespan(tasks.ground, makespan);
        expect_solved_with_makespan(tasks.lifted, makespan);
    }
}

/// The tasks of a fixture of tests/support/data/planning/tasks: domain_<name>.pddl and <name>-1.pddl in `directory`.
TaskPair parse_fixture_tasks(const std::string& directory, const std::string& name)
{
    const auto fixture_root = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks" / directory;
    return make_task_pair(
        tyr::planning::Task<LiftedTag>::create(make_test_parser(fixture_root / ("domain_" + name + ".pddl")).parse_task(fixture_root / (name + "-1.pddl"))));
}

TaskPair deadline_tasks(int number)
{
    auto parser = make_test_parser(task_fixture("timed-mutex/domain_deadline.pddl"), { .strict = true, .add_action_costs = false });
    const auto problem = task_fixture("timed-mutex/deadline-" + std::to_string(number) + ".pddl");
    return make_task_pair(tyr::planning::Task<LiftedTag>::create(parser.parse_task(problem)));
}

TEST(TyrPlanningSearchEngineTest, TimedLiteralDeadlinesUseTheSameToleranceAsTheSchedule)
{
    const auto tasks = deadline_tasks(2);
    const auto literals = tasks.lifted->task().timed_literals();
    const auto due = [&](ygg::float_t time) { return tyr::planning::due_timed_literals_end(literals, {}, time).value; };
    // One record per time: 0, 0.4 (two literals), 0.8, 0.8001, 1e9.
    EXPECT_EQ(literals.size(), 5);
    EXPECT_EQ(due(0), 1);
    EXPECT_EQ(due(0.4), 2);
    EXPECT_EQ(due(std::nextafter(0.8, 0.0)), 3);
    EXPECT_EQ(due(0.8), 3);
    EXPECT_EQ(due(std::nextafter(0.8, 1.0)), 3);
    EXPECT_EQ(due(1e9 - 0.01), 4);
    EXPECT_EQ(due(std::nextafter(1e9, 0.0)), 5);
    expect_solved_with_makespan(tasks.ground, 0.8);
    expect_solved_with_makespan(tasks.lifted, 0.8);
}

/// A custom strategy that ignores future timed literals: it accepts a state the task's goal rejects.
template<TaskKind Kind>
class CurrentGoalStrategy final : public tyr::planning::GoalStrategy<Kind>
{
public:
    [[nodiscard]] tyr::planning::GoalStrategyPtr<Kind> make_worker(urd::index<tyr::planning::Worker>) const override
    { return std::make_shared<CurrentGoalStrategy>(); }

    bool is_static_goal_satisfied(const tyr::planning::Task<Kind>& task) override
    { return tyr::planning::is_statically_applicable(task.task().goal(), task.static_state()); }

    bool is_dynamic_goal_satisfied(const tyr::planning::StateBuilderView<Kind>&, const tyr::planning::StateBuilderView<Kind>& state) override
    {
        const auto& task = *state.context().task();
        return std::ranges::empty(state.timeline().open())
               && tyr::planning::is_dynamically_applicable(task.task().goal(), tyr::planning::StateContext<Kind>(task, state));
    }
};

/// Both jobs meet the current goal at 1. The goal becomes false at 3 and only the second problem restores it at 5.
TEST(TyrPlanningSearchEngineTest, TimedLiteralGoalsMustRemainTrue)
{
    const auto check = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task, bool restored)
    {
        auto context = make_search_context(task);
        const auto initial = context.repository->initial_node(*context.axiom_evaluator);
        const auto starts = context.environment->successors(initial);
        const auto start = std::ranges::find_if(starts,
                                                [](const auto& step)
                                                {
                                                    const auto state = built_state(step.node());
                                                    const auto open = state.timeline().open();
                                                    return !open.empty() && open[0].min_duration().value == 1;
                                                });
        ASSERT_NE(start, starts.end());
        const auto ends = context.environment->successors(urd::built_view(start->node()));
        const auto end = std::ranges::find_if(ends, [](const auto& step) { return std::ranges::empty(built_state(step.node()).timeline().open()); });
        ASSERT_NE(end, ends.end());
        ASSERT_EQ(end->node().total_time(), 1);
        const auto seed = built_state(initial);
        const auto early = built_state(end->node());
        auto current = CurrentGoalStrategy<Kind> {};
        auto goal = tyr::planning::ConjunctiveGoalStrategy<Kind>(context.axiom_evaluator);
        EXPECT_TRUE(current.is_dynamic_goal_satisfied(seed, early));
        EXPECT_FALSE(goal.is_dynamic_goal_satisfied(seed, early));

        using Label = tyr::planning::TransitionVariantChildView<Kind>;
        const auto replay = [&](std::span<const Label> labels) { return tyr::planning::replay_transitions<Kind>(*context.environment, initial, labels); };
        const auto job = std::array<Label, 2> { start->label(), end->label() };
        EXPECT_THROW(static_cast<void>(replay(job)), std::invalid_argument);
        if (restored)
        {
            const auto event = std::ranges::find_if(starts, [](const auto& step) { return step.node().total_time() == 3; });
            ASSERT_NE(event, starts.end());
            const auto timed = event->label();
            const auto ordered = std::array<Label, 5> { job[0], job[1], timed, timed, timed };
            const auto reordered = std::array<Label, 5> { job[0], timed, timed, timed, job[1] };
            const auto plan = replay(ordered);
            const auto other = replay(reordered);
            EXPECT_TRUE(std::ranges::equal(plan.times, std::array { 0, 1, 3, 5, 9 }));
            EXPECT_TRUE(std::ranges::equal(other.times, std::array { 0, 3, 5, 9, 1 }));
            for (const auto* result : { &plan, &other })
            {
                EXPECT_EQ(result->schedule_metric, 5);
                EXPECT_EQ(urd::built(urd::built(result->successors.back()).node).total_time, 9);
            }
        }

        for_each_execution_mode(
            [&](size_t workers, bool concurrent)
            {
                SCOPED_TRACE(workers);
                SCOPED_TRACE(concurrent);
                auto search = make_search_context(task, concurrent);
                auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
                auto options = tyr::planning::astar_eager::Options<Kind> {};
                options.num_search_workers = workers;
                options.state_ownership = search.ownership;
                options.search_budget.max_num_states = 64;
                auto events = std::make_shared<RecordingAStarLayerEventHandler<Kind>>();
                options.event_handler = events;
                const auto result = tyr::planning::astar_eager::find_solution(*search.environment, *heuristic, options);
                EXPECT_EQ(events->end_status, result.status);
                if (!restored)
                {
                    EXPECT_EQ(result.status, tyr::planning::SearchStatus::EXHAUSTED);
                    EXPECT_FALSE(result.plan);
                    EXPECT_FALSE(events->solved_metric);
                    return;
                }
                ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
                ASSERT_TRUE(result.plan);
                EXPECT_EQ(result.plan->metric(), 5);
                EXPECT_EQ(events->solved_metric, 5);
                EXPECT_TRUE(std::ranges::is_permutation(result.plan->times(), std::array { 0, 1, 3, 5 }));
                expect_plan_replays(search, *result.plan);
            });
    };
    for (const auto number : { 1, 4 })
    {
        SCOPED_TRACE(number);
        const auto tasks = deadline_tasks(number);
        check(tasks.ground, number == 4);
        check(tasks.lifted, number == 4);
    }
}

/// Waiting for the timed addition takes 9. Starting just after the deletion at 3 makes the goal permanent sooner.
TEST(TyrPlanningSearchEngineTest, AStarFindsTheEarlierPermanentGoal)
{
    const auto tasks = deadline_tasks(5);
    expect_solved_with_makespan(tasks.ground, 4 + tyr::planning::temporal_epsilon);
    expect_solved_with_makespan(tasks.lifted, 4 + tyr::planning::temporal_epsilon);
}

/// Only the starts have effects. Projection drops each end, but the deadline at 3 still distinguishes the slow job.
TEST(TyrPlanningSearchEngineTest, TimedLiteralStateIdentitySurvivesProjection)
{
    const auto tasks = deadline_tasks(3);
    const auto check = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task)
    {
        auto context = make_search_context(task);
        const auto initial = context.repository->initial_node(*context.axiom_evaluator);
        auto finished = OwnedNodeBuilderViewList<Kind> {};
        for (const auto& start : context.environment->successors(initial))
        {
            if (std::ranges::empty(built_state(start.node()).timeline().open()))
                continue;
            for (const auto& end : context.environment->successors(urd::built_view(start.node())))
            {
                if (!std::ranges::empty(built_state(end.node()).timeline().open()))
                    continue;
                finished.push_back(packed<Kind>(end.node()));
                using Label = tyr::planning::TransitionVariantChildView<Kind>;
                const auto labels = std::array<Label, 2> { start.label(), end.label() };
                const auto replay = [&] { return tyr::planning::replay_transitions<Kind>(*context.environment, initial, std::span<const Label>(labels)); };
                if (finished.back().total_time() < 3)
                {
                    const auto plan = replay();
                    ASSERT_EQ(plan.times.size(), 2);
                    EXPECT_EQ(plan.times.back(), finished.back().total_time());
                }
                else
                {
                    EXPECT_THROW(static_cast<void>(replay()), std::invalid_argument);
                }
            }
        }
        ASSERT_EQ(finished.size(), 3);
        std::ranges::sort(finished, {}, [](const auto& node) { return node.total_time(); });
        ASSERT_EQ(finished[0].total_time(), 1);
        ASSERT_EQ(finished[1].total_time(), 2);
        ASSERT_EQ(finished[2].total_time(), 4);
        const auto early = built_state(finished[0]);
        const auto late = built_state(finished[2]);
        EXPECT_TRUE(urd::equal_content(early.fact_storage(), late.fact_storage()));
        EXPECT_TRUE(urd::equal_content(early.timeline().network(), late.timeline().network()));
        EXPECT_EQ(early.timeline().next_timed_literal().value, 0);
        EXPECT_EQ(late.timeline().next_timed_literal().value, 0);
        EXPECT_EQ(early.timeline().due_timed_literals_end().value, 0);
        EXPECT_EQ(late.timeline().due_timed_literals_end().value, 1);
        EXPECT_EQ(early.pack().index(), finished[1].state().index());
        EXPECT_NE(early.pack().index(), late.pack().index());
        auto goal = tyr::planning::ConjunctiveGoalStrategy<Kind>(context.axiom_evaluator);
        EXPECT_TRUE(goal.is_dynamic_goal_satisfied(built_state(initial), early));
        EXPECT_FALSE(goal.is_dynamic_goal_satisfied(built_state(initial), late));

        auto resumed = make_search_context(task);
        auto options = tyr::planning::brfs::Options<Kind> {};
        options.search_budget.max_num_states = 32;
        const auto expect_due = [&]
        {
            const auto result = tyr::planning::brfs::find_solution(*resumed.environment, options);
            ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
            ASSERT_TRUE(result.plan);
            ASSERT_EQ(result.plan->times().size(), 1);
            EXPECT_EQ(result.plan->times().front(), 3);
            EXPECT_EQ(result.plan->metric(), 4);
            EXPECT_EQ(result.plan->goal_node().total_time(), 4);
        };
        options.start_node = packed<Kind>(finished[2]);
        expect_due();
        options.start_node.emplace(tyr::planning::keyed_node<Kind>(early.pack().index(), 4, { .total_time = 4 }), context.repository.get());
        EXPECT_THROW(static_cast<void>(tyr::planning::brfs::find_solution(*resumed.environment, options)), std::invalid_argument);
        options.start_node = packed<Kind>(finished[1]);
        const auto result = tyr::planning::brfs::find_solution(*resumed.environment, options);
        ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
        ASSERT_TRUE(result.plan);
        EXPECT_TRUE(result.plan->empty());
        EXPECT_EQ(result.plan->goal_node().total_time(), 2);
        EXPECT_EQ(result.plan->metric(), 2);
    };
    check(tasks.ground);
    check(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, TimedLiteralSearchIsIndependentOfSuccessorOrder)
{
    const auto tasks = deadline_tasks(3);
    const auto solve = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task)
    {
        for_each_execution_mode(
            [&](size_t workers, bool concurrent)
            {
                SCOPED_TRACE(workers);
                SCOPED_TRACE(concurrent);
                auto context = make_search_context(task, concurrent);
                auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
                const auto check = [&](const tyr::planning::SearchResult<Kind>& result, bool shortest = true)
                {
                    ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
                    ASSERT_TRUE(result.plan);
                    ASSERT_TRUE(result.goal_node);
                    const auto times = result.plan->times();
                    ASSERT_FALSE(times.empty());
                    const auto finish = std::ranges::max(times);
                    if (shortest)
                    {
                        EXPECT_EQ(times.size(), 2);
                        EXPECT_TRUE(finish == 1 || finish == 2);
                    }
                    if (finish >= 3)
                    {
                        EXPECT_NE(std::ranges::find(times, 3), times.end());
                    }
                    EXPECT_EQ(result.goal_node->total_time(), finish);
                    expect_plan_replays(context, *result.plan);
                };
                for (std::uint64_t seed = 0; seed < (workers == 1 ? 12U : 1U); ++seed)
                {
                    SCOPED_TRACE(seed);
                    const auto configure = [&](auto& options)
                    {
                        options.num_search_workers = workers;
                        options.state_ownership = context.ownership;
                        options.search_budget.max_num_states = 32;
                        options.shuffle_successors = true;
                        options.random_seed = seed;
                    };
                    auto breadth = tyr::planning::brfs::Options<Kind> {};
                    configure(breadth);
                    check(tyr::planning::brfs::find_solution(*context.environment, breadth));
                    auto astar = tyr::planning::astar_eager::Options<Kind> {};
                    configure(astar);
                    const auto best = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, astar);
                    check(best);
                    ASSERT_TRUE(best.plan);
                    EXPECT_EQ(best.plan->metric(), 1);
                    astar.cost_mode = CostMode::UNIT;
                    check(tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, astar));
                    if (workers == 1)
                    {
                        auto greedy = tyr::planning::gbfs_lazy::Options<Kind> {};
                        configure(greedy);
                        check(tyr::planning::gbfs_lazy::find_solution(*context.environment, *heuristic, greedy), false);
                    }
                }
            });
    };
    solve(tasks.ground);
    solve(tasks.lifted);
}

/// A timed when gives its effect at the end where its start part held (the plan prepares first: 1, then 2, separated by
/// epsilon); the plan's schedule gives each step a time.
TEST(TyrPlanningSearchEngineTest, SolvesTasksWithTimedWhens)
{
    const auto solve = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task, double makespan)
    {
        auto context = make_search_context(task);
        auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
        auto options = tyr::planning::astar_eager::Options<Kind> {};
        options.search_budget.max_num_states = 1000;
        const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);
        ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
        ASSERT_TRUE(result.plan.has_value());
        EXPECT_NEAR(result.plan->cost(), makespan, 1e-9);
        expect_plan_replays(context, *result.plan);
        EXPECT_EQ(result.plan->times().size(), result.plan->length());
        EXPECT_NEAR(result.plan->times().back() - result.plan->times().front(), makespan - result.plan->times().front(), 1e-9);
    };
    const auto timed_when = parse_fixture_tasks("durations", "timed_when");
    solve(timed_when.ground, 3 + tyr::planning::temporal_epsilon);
    solve(timed_when.lifted, 3 + tyr::planning::temporal_epsilon);
}

/// ?duration in an end effect of an action whose start fixes its duration (3) is a number: its square reaches the level
/// use needs within tyr's tolerance (9 against 9.0000000000001), and the plan's schedule gives the charge its duration.
TEST(TyrPlanningSearchEngineTest, SolvesTasksWithFixedDurationsInEffects)
{
    const auto solve = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task)
    {
        auto context = make_search_context(task);
        auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
        auto options = tyr::planning::astar_eager::Options<Kind> {};
        options.search_budget.max_num_states = 1000;
        const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);
        ASSERT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
        ASSERT_TRUE(result.plan.has_value());
        expect_plan_replays(context, *result.plan);
        ASSERT_EQ(result.plan->times().size(), result.plan->length());
        auto longest = 0.0;
        for (const auto duration : result.plan->durations())
            if (!std::isnan(duration))
                longest = std::max(longest, static_cast<double>(duration));
        EXPECT_NEAR(longest, 3, 1e-9);
    };
    const auto fixed = parse_fixture_tasks("durations", "edge_fixed");
    solve(fixed.ground);
    solve(fixed.lifted);
}

/// tyr reads ?duration only in effects of an action whose start fixes it: in a condition (condition), or in an effect
/// of an action whose duration its bounds leave open (nonlinear), the translation rejects the task.
TEST(TyrPlanningSearchEngineTest, RejectsDurationsNotFixedWhereRead)
{
    EXPECT_THROW(static_cast<void>(parse_fixture_tasks("durations", "condition")), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(parse_fixture_tasks("durations", "nonlinear")), std::invalid_argument);
}

/// The searches keep one path value per state: they search a metric that never decreases as total-cost or total-time
/// grows (total-cost plus total-time: the plan's 5 and 2), and reject one that may (total-cost minus total-time) and a
/// maximized one (TemporalTransitionsAccumulateTotalCostAndTotalTime and ...ExposeAMaximizedMetric check the nodes).
/// A metric of total-cost and total-time is searched, total-cost the accumulator (:action-costs) or an ordinary function;
/// a maximized one, and (for A*) one a transition lowers, are not.
TEST(TyrPlanningSearchEngineTest, SearchesMinimizedMetrics)
{
    const auto solve = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task, ygg::float_t cost)
    {
        auto context = make_search_context(task);
        auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
        const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, tyr::planning::astar_eager::Options<Kind> {});
        ASSERT_TRUE(result.plan);
        ASSERT_TRUE(result.goal_node);
        EXPECT_EQ(result.goal_node->accumulators(), result.plan->goal_node().accumulators());
        EXPECT_DOUBLE_EQ(result.plan->cost(), cost);
    };
    const auto reject = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task)
    {
        auto context = make_search_context(task);
        auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
        EXPECT_THROW(
            static_cast<void>(tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, tyr::planning::astar_eager::Options<Kind> {})),
            std::invalid_argument);
    };
    const auto combined = parse_fixture_tasks("durations", "combined");
    solve(combined.ground, 7);
    solve(combined.lifted, 7);
    const auto squared_cost = parse_fixture_tasks("durations", "squared_cost");
    solve(squared_cost.ground, 25);
    solve(squared_cost.lifted, 25);
    const auto decreasing = parse_fixture_tasks("durations", "decreasing");
    reject(decreasing.ground);
    reject(decreasing.lifted);
    const auto fixture_root = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/maximize";
    const auto maximize =
        make_task_pair(tyr::planning::Task<LiftedTag>::create(make_test_parser(fixture_root / "domain.pddl").parse_task(fixture_root / "maximize-1.pddl")));
    reject(maximize.ground);
    reject(maximize.lifted);
}

/// ipc2006 rovers-metric-time: ?duration in a duration constraint read from the energy and in an end effect (fixed at
/// the start, so the energy stays a number): A* explores its first test task (a budget of states: blind search does not
/// solve it quickly).
TEST(TyrPlanningSearchEngineTest, ExploresRoversMetricTime)
{
    const auto domain = std::filesystem::path(BENCHMARKS_DIR) / "temporal" / "tests" / "ipc2006-rovers-metric-time";
    const auto tasks = make_task_pair(tyr::planning::Task<LiftedTag>::create(make_test_parser(domain / "domain.pddl").parse_task(domain / "test-1.pddl")));
    const auto explore = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task)
    {
        auto context = make_search_context(task);
        auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
        auto options = tyr::planning::astar_eager::Options<Kind> {};
        options.search_budget.max_num_states = 2000;
        const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);
        EXPECT_TRUE(result.status == tyr::planning::SearchStatus::OUT_OF_STATES || result.status == tyr::planning::SearchStatus::SOLVED);
        EXPECT_GT(result.statistics.num_expanded(), 0);
    };
    explore(tasks.ground);
    explore(tasks.lifted);
}

TEST(TyrPlanningSearchEngineTest, PublishesScheduledTemporalPlans)
{
    const auto tasks = parse_temporal_tasks();
    const auto check = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task)
    {
        for_each_execution_mode(
            [&](size_t workers, bool concurrent)
            {
                auto context = make_search_context(task, concurrent);
                auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
                auto options = tyr::planning::astar_eager::Options<Kind> {};
                options.num_search_workers = workers;
                options.state_ownership = context.ownership;
                auto events = std::make_shared<RecordingAStarLayerEventHandler<Kind>>();
                options.event_handler = events;
                const auto result = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);
                ASSERT_TRUE(result.plan);
                ASSERT_FALSE(result.plan->empty());
                EXPECT_EQ(events->solved_metric, result.plan->metric());
                EXPECT_EQ(events->times.size(), result.plan->length());
                EXPECT_TRUE(std::ranges::equal(events->times, result.plan->times()));
                EXPECT_TRUE(
                    std::ranges::equal(events->durations, result.plan->durations(), [](auto a, auto b) { return a == b || (std::isnan(a) && std::isnan(b)); }));

                options.start_node = tyr::tests::packed<Kind>(result.plan->goal_node());
                events = std::make_shared<RecordingAStarLayerEventHandler<Kind>>();
                options.event_handler = events;
                const auto initial = tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options);
                ASSERT_TRUE(initial.plan);
                EXPECT_TRUE(initial.plan->empty());
                EXPECT_EQ(events->solved_metric, initial.plan->metric());
                EXPECT_TRUE(events->times.empty());
            });
    };
    check(tasks.ground);
    check(tasks.lifted);
}

/// Custom strategies can accept the start or an intermediate state before the task's goal holds.
TEST(TyrPlanningSearchEngineTest, ReportsTemporalValidationFailureWithoutPublishingSolution)
{
    const auto tasks = parse_temporal_tasks();
    const auto check = []<TaskKind Kind>(const tyr::planning::TaskPtr<Kind>& task)
    {
        for_each_execution_mode(
            [&](size_t workers, bool concurrent)
            {
                const auto reject = [&](tyr::planning::GoalStrategyPtr<Kind> goal)
                {
                    auto context = make_search_context(task, concurrent);
                    auto heuristic = tyr::planning::BlindHeuristic<Kind>::create();
                    auto options = tyr::planning::astar_eager::Options<Kind> {};
                    options.num_search_workers = workers;
                    options.state_ownership = context.ownership;
                    options.goal_strategy = std::move(goal);
                    auto events = std::make_shared<RecordingAStarLayerEventHandler<Kind>>();
                    options.event_handler = events;
                    EXPECT_THROW(static_cast<void>(tyr::planning::astar_eager::find_solution(*context.environment, *heuristic, options)),
                                 std::invalid_argument);
                    EXPECT_EQ(events->end_status, tyr::planning::SearchStatus::FAILED);
                    EXPECT_FALSE(events->solved_metric);
                };
                reject(std::make_shared<AlwaysGoalStrategy<Kind>>());
                reject(std::make_shared<NonRootGoalStrategy<Kind>>());
            });
    };
    check(tasks.ground);
    check(tasks.lifted);
}

/// The deterministic environment is not made for a task with oneof effects.
TEST(TyrPlanningSearchEngineTest, DeterministicEnvironmentRejectsOneof)
{
    const auto domain = std::filesystem::path(BENCHMARKS_DIR) / "nondeterministic" / "tests" / "ipc2008-faults";
    const auto task = tyr::planning::Task<LiftedTag>::create(make_test_parser(domain / "domain.pddl").parse_task(domain / "test-1.pddl"));
    EXPECT_THROW(static_cast<void>(make_search_context(task)), std::invalid_argument);
}
}
}
