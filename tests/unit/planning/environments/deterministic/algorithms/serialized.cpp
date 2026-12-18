// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "planning/parser.hpp"

#include <algorithm>
#include <chrono>
#include <concepts>
#include <filesystem>
#include <functional>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager.hpp>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/brfs.hpp>
#include <tyr/planning/environments/deterministic/algorithms/brfs/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/concepts.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/search_budget.hpp>
#include <tyr/planning/environments/deterministic/algorithms/serialized.hpp>
#include <tyr/planning/environments/deterministic/algorithms/serialized/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/statistics.hpp>
#include <tyr/planning/environments/deterministic/algorithms/utils.hpp>
#include <tyr/planning/environments/deterministic/plans/plan_view.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_view.hpp>
#include <tyr/planning/nodes/node_concepts.hpp>
#include <tyr/planning/nodes/node_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/strategies/goal.hpp>
#include <tyr/planning/strategies/pruning.hpp>
#include <tyr/planning/successors/successor_generator.hpp>
#include <tyr/planning/tasks/ground/task.hpp>
#include <tyr/planning/tasks/lifted/task.hpp>
#include <urd/repr/queues/queue.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>
#include <yggdrasil/execution/onetbb.hpp>
#include <yggdrasil/serialization/json.hpp>
#include <yggdrasil/serialization/json_suite.hpp>

namespace tyr::tests
{
namespace
{
struct GroundSearchContext
{
    tyr::planning::TaskPtr<GroundTag> task;
    tyr::planning::StateRepositoryPtr<GroundTag> state_repository;
    tyr::planning::AxiomEvaluatorPtr<GroundTag> axiom_evaluator;
    tyr::planning::SuccessorGeneratorPtr<GroundTag> successor_generator;
};

GroundSearchContext create_gripper_context()
{
    const auto root = std::filesystem::path(BENCHMARKS_DIR);
    const auto domain_file = root / "classical/tests/gripper/domain.pddl";
    const auto task_file = root / "classical/tests/gripper/test-1.pddl";

    auto execution_context = ygg::ExecutionContext::create(1);
    auto task = tyr::planning::Task<LiftedTag>(make_test_parser(domain_file).parse_task(task_file)).instantiate_ground_task(*execution_context).task;
    auto axiom_evaluator = tyr::planning::AxiomEvaluator<GroundTag>::create(task, execution_context);
    auto state_repository = tyr::planning::StateRepository<GroundTag>::create(task);
    auto successor_generator = tyr::planning::SuccessorGenerator<GroundTag>::create(task, execution_context);

    return GroundSearchContext { std::move(task), std::move(state_repository), std::move(axiom_evaluator), std::move(successor_generator) };
}

GroundSearchContext make_worker_context(const GroundSearchContext& source)
{
    auto execution_context = ygg::ExecutionContext::create(1);
    return GroundSearchContext { source.task,
                                 source.state_repository->make_worker(tyr::planning::StorageSharing::PRIVATE),
                                 source.axiom_evaluator->make_worker(execution_context),
                                 source.successor_generator->make_worker(execution_context) };
}

class NeverSatisfiedGoalStrategy : public tyr::planning::GoalStrategy<GroundTag>
{
public:
    [[nodiscard]] tyr::planning::GoalStrategyPtr<GroundTag> make_worker(urd::index<tyr::planning::Worker>) const override { return nullptr; }

    bool is_static_goal_satisfied(const tyr::planning::Task<GroundTag>& task) override
    {
        static_cast<void>(task);
        return true;
    }

    bool is_dynamic_goal_satisfied(const tyr::planning::StateBuilderView<GroundTag>&, const tyr::planning::StateBuilderView<GroundTag>&) override
    { return false; }
};

class SatisfiedGoalStrategy : public NeverSatisfiedGoalStrategy
{
public:
    bool is_dynamic_goal_satisfied(const tyr::planning::StateBuilderView<GroundTag>&, const tyr::planning::StateBuilderView<GroundTag>&) override
    { return true; }
};

class StaticallyImpossibleGoalStrategy : public NeverSatisfiedGoalStrategy
{
public:
    bool is_static_goal_satisfied(const tyr::planning::Task<GroundTag>&) override { return false; }
};

class TrackingGoalStrategy : public NeverSatisfiedGoalStrategy
{
public:
    size_t num_static_calls = 0;
    urd::Store<urd::sequence<const tyr::planning::StateRepository<GroundTag>*>> seed_repositories;
    urd::Store<urd::sequence<urd::index<tyr::planning::State<GroundTag>>>> seed_indices;

    bool is_static_goal_satisfied(const tyr::planning::Task<GroundTag>&) override
    {
        ++num_static_calls;
        return true;
    }

    bool is_dynamic_goal_satisfied(const tyr::planning::StateBuilderView<GroundTag>& seed_state, const tyr::planning::StateBuilderView<GroundTag>&) override
    {
        seed_repositories.push_back(&seed_state.context());
        seed_indices.push_back(seed_state.pack().index());
        return false;
    }
};

class AlwaysPruningStrategy : public tyr::planning::PruningStrategy<GroundTag>
{
public:
    [[nodiscard]] tyr::planning::PruningStrategyPtr<GroundTag> make_worker(urd::index<tyr::planning::Worker>) const override { return nullptr; }

    bool should_prune_state(const tyr::planning::StateBuilderView<GroundTag>&) override { return true; }

    bool should_prune_successor_state(const tyr::planning::StateBuilderView<GroundTag>&, const tyr::planning::StateBuilderView<GroundTag>&, bool) override
    { return true; }
};

/// The results a scripted solver returns in turn (moved in: a result owns its plan).
template<typename... Results>
urd::Store<urd::queue<tyr::planning::SearchResult<GroundTag>>, urd::fifo> results_of(Results&&... results)
{
    auto scripted = urd::Store<urd::queue<tyr::planning::SearchResult<GroundTag>>, urd::fifo> {};
    (scripted.push(std::forward<Results>(results)), ...);
    return scripted;
}

/// Public members, as the solvers it stands in for.
struct ScriptedSolver
{
    struct Options
    {
        std::optional<tyr::planning::OwnedNodeBuilderView<GroundTag>> start_node;
        tyr::planning::GoalStrategyPtr<GroundTag> goal_strategy;
        tyr::planning::SearchBudget search_budget;
    };

    std::shared_ptr<urd::Store<urd::queue<tyr::planning::SearchResult<GroundTag>>, urd::fifo>> results;
    std::shared_ptr<tyr::planning::Environment<tyr::DeterministicTag, GroundTag>> environment;
    Options own_options;

    /// Its options, as a solver offers them (serialized::SolverConcept).
    [[nodiscard]] Options& options() noexcept { return own_options; }

    [[nodiscard]] const Options& options() const noexcept { return own_options; }

    explicit ScriptedSolver(urd::Store<urd::queue<tyr::planning::SearchResult<GroundTag>>, urd::fifo> results_,
                            std::shared_ptr<tyr::planning::Environment<tyr::DeterministicTag, GroundTag>> environment_ = nullptr) :
        results(std::make_shared<urd::Store<urd::queue<tyr::planning::SearchResult<GroundTag>>, urd::fifo>>(std::move(results_))),
        environment(std::move(environment_))
    {
    }

    tyr::planning::OwnedNodeBuilderView<GroundTag> normalize_start_node(std::optional<tyr::planning::OwnedNodeBuilderView<GroundTag>> start_node)
    {
        if (!start_node)
            start_node = own_options.start_node;
        if (!environment)
            throw std::invalid_argument("ScriptedSolver::normalize_start_node(): context is required.");
        const auto node = tyr::planning::normalize_start_node(*environment, start_node);
        return tyr::planning::OwnedNodeBuilderView<GroundTag>(tyr::planning::keyed_node<GroundTag>(urd::resolve(node, state_repository())),
                                                              &state_repository());
    }

    [[nodiscard]] tyr::planning::StateRepository<GroundTag>& state_repository() const
    {
        if (!environment)
            throw std::invalid_argument("ScriptedSolver::state_repository(): context is required.");
        return *environment->state_repository();
    }

    tyr::planning::SearchResult<GroundTag> solve()
    {
        auto result = std::move(results->front());
        results->pop();
        return result;
    }
};

/// ScriptedSolver without normalize_start_node.
struct SolverWithoutNormalization
{
    ScriptedSolver::Options own_options;

    /// Its options, as a solver offers them (serialized::SolverConcept).
    [[nodiscard]] ScriptedSolver::Options& options() noexcept { return own_options; }

    [[nodiscard]] const ScriptedSolver::Options& options() const noexcept { return own_options; }

    tyr::planning::SearchResult<GroundTag> solve();
};

struct NoncopyableSolver : ScriptedSolver
{
    NoncopyableSolver(const NoncopyableSolver&) = delete;
    NoncopyableSolver& operator=(const NoncopyableSolver&) = delete;
    NoncopyableSolver(NoncopyableSolver&&) = delete;
    NoncopyableSolver& operator=(NoncopyableSolver&&) = delete;
    ~NoncopyableSolver() = default;
};

struct OptionsWithoutStateLimit : ScriptedSolver::Options
{
    struct
    {
        std::optional<std::chrono::steady_clock::duration> max_time;
    } search_budget;
};

static_assert(!tyr::planning::SolverOptionsConcept<OptionsWithoutStateLimit, GroundTag>);
static_assert(tyr::planning::SolverConcept<ScriptedSolver, GroundTag>);
static_assert(tyr::planning::SolverConcept<NoncopyableSolver, GroundTag>);
static_assert(!tyr::planning::SolverConcept<SolverWithoutNormalization, GroundTag>);
static_assert(!tyr::planning::SolverConcept<ScriptedSolver, LiftedTag>);
static_assert(!tyr::planning::SolverConcept<ScriptedSolver, int>);
static_assert(tyr::planning::SolverOptionsConcept<ScriptedSolver::Options, GroundTag>);
static_assert(tyr::planning::SolverOptionsConcept<ScriptedSolver::Options&, GroundTag>);
static_assert(!tyr::planning::SolverOptionsConcept<const ScriptedSolver::Options&, GroundTag>);
static_assert(!tyr::planning::SolverOptionsConcept<ScriptedSolver::Options, LiftedTag>);
static_assert(!tyr::planning::SolverOptionsConcept<ScriptedSolver::Options, int>);
static_assert(tyr::planning::serialized::SerializedSolverConcept<ScriptedSolver, GroundTag>);
static_assert(!tyr::planning::serialized::SerializedSolverConcept<SolverWithoutNormalization, GroundTag>);
static_assert(!tyr::planning::serialized::SerializedSolverConcept<NoncopyableSolver, GroundTag>);

struct SubsearchStatistics
{
    size_t sequence = 0;
};

template<typename Stats = tyr::planning::Statistics>
class RecordingSerializedEventHandler : public tyr::planning::serialized::EventHandler<GroundTag, Stats>
{
public:
    size_t num_search_starts = 0;
    size_t num_search_ends = 0;
    size_t num_subsearch_starts = 0;
    size_t num_subsearch_ends = 0;
    std::chrono::steady_clock::duration start_subsearch_delay {};
    tyr::planning::serialized::Statistics<Stats> statistics;

    void on_start_search() override
    {
        ++num_search_starts;
        statistics.clear();
    }

    void on_start_subsearch(ygg::uint_t) override
    {
        ++num_subsearch_starts;
        std::this_thread::sleep_for(start_subsearch_delay);
    }

    void add_subsearch_statistics(const tyr::planning::Statistics& search_statistics, const Stats& solver_statistics) override
    {
        statistics.add_search_statistics(search_statistics);
        statistics.add_solver_statistics(solver_statistics);
    }

    void on_end_subsearch(ygg::uint_t, tyr::planning::SearchStatus) override { ++num_subsearch_ends; }

    void on_end_search(tyr::planning::SearchStatus, const tyr::planning::Statistics&) override { ++num_search_ends; }

    void on_solved(const tyr::planning::PlanBuilderView<tyr::DeterministicTag, GroundTag>&) override {}
};

class RecordingIwEventHandler : public tyr::planning::iw::EventHandler<GroundTag>
{
public:
    explicit RecordingIwEventHandler(std::chrono::steady_clock::duration end_arity_delay_ = {}) : end_arity_delay(end_arity_delay_) {}

    size_t num_search_starts = 0;
    size_t num_search_ends = 0;
    size_t num_arity_starts = 0;
    size_t num_arity_ends = 0;
    std::chrono::steady_clock::duration start_arity_delay {};
    std::chrono::steady_clock::duration end_arity_delay;
    tyr::planning::iw::Statistics<GroundTag> recorded_statistics;

    void on_start_search(ygg::uint_t) override
    {
        recorded_statistics.clear();
        ++num_search_starts;
    }

    void on_start_arity(ygg::uint_t) override
    {
        ++num_arity_starts;
        std::this_thread::sleep_for(start_arity_delay);
    }

    void on_end_arity(ygg::uint_t, tyr::planning::SearchStatus) override
    {
        ++num_arity_ends;
        std::this_thread::sleep_for(end_arity_delay);
    }

    void on_end_search(tyr::planning::SearchStatus, const tyr::planning::Statistics&) override { ++num_search_ends; }

    void on_solved(ygg::uint_t arity) override { recorded_statistics.set_solution_arity(arity); }

    [[nodiscard]] const tyr::planning::iw::Statistics<GroundTag>& statistics() const override { return recorded_statistics; }
};
}

TEST(TyrPlanningSerialized, StatisticsClearResetsCountersAndProgressSnapshots)
{
    auto statistics = tyr::planning::Statistics();
    statistics.increment_num_generated_successors();
    statistics.increment_num_expanded();
    statistics.increment_num_deadends();
    statistics.increment_num_pruned();
    statistics.increment_num_generated_candidates(false);
    statistics.increment_num_generated_candidates(true);

    auto progress_statistics = tyr::planning::ProgressStatistics();
    progress_statistics.add_snapshot(statistics);

    ASSERT_EQ(progress_statistics.size(), 1);
    ASSERT_FALSE(progress_statistics.empty());
    ASSERT_EQ(progress_statistics.snapshots().size(), 1);
    EXPECT_EQ(progress_statistics.snapshots().front().num_generated_successors(), 1);
    EXPECT_EQ(progress_statistics.snapshots().front().num_generated_candidates(), 2);
    EXPECT_EQ(progress_statistics.snapshots().front().num_transferred_candidates(), 1);
    EXPECT_EQ(statistics.num_generated_successors(), 1);
    EXPECT_EQ(statistics.num_expanded(), 1);
    EXPECT_EQ(statistics.num_deadends(), 1);
    EXPECT_EQ(statistics.num_pruned(), 1);
    EXPECT_EQ(statistics.num_generated_candidates(), 2);
    EXPECT_EQ(statistics.num_transferred_candidates(), 1);
    EXPECT_DOUBLE_EQ(statistics.communication_overhead(), 0.5);

    statistics.clear();
    EXPECT_EQ(progress_statistics.snapshots().front().num_generated_candidates(), 2);
    EXPECT_EQ(progress_statistics.snapshots().front().num_transferred_candidates(), 1);
    progress_statistics.clear();

    EXPECT_EQ(statistics.num_generated_successors(), 0);
    EXPECT_EQ(statistics.num_expanded(), 0);
    EXPECT_EQ(statistics.num_deadends(), 0);
    EXPECT_EQ(statistics.num_pruned(), 0);
    EXPECT_EQ(statistics.num_generated_candidates(), 0);
    EXPECT_EQ(statistics.num_transferred_candidates(), 0);
    EXPECT_DOUBLE_EQ(statistics.communication_overhead(), 0.0);
    EXPECT_TRUE(progress_statistics.empty());
    EXPECT_EQ(progress_statistics.size(), 0);
    EXPECT_TRUE(progress_statistics.snapshots().empty());
}

TEST(TyrPlanningSerialized, StatisticsAggregatesAndClearsDestinationLockMetrics)
{
    auto statistics = tyr::planning::Statistics {};
    statistics.add_destination_lock_statistics(std::chrono::nanoseconds(3), std::chrono::nanoseconds(5));
    statistics.increment_num_generated_candidates(false);

    auto other = tyr::planning::Statistics {};
    other.add_destination_lock_statistics(std::chrono::nanoseconds(7), std::chrono::nanoseconds(11));
    other.increment_num_generated_candidates(true);
    other.increment_num_generated_candidates(true);
    statistics.add(other);

    EXPECT_EQ(statistics.num_destination_lock_acquisitions(), 2);
    EXPECT_EQ(statistics.destination_lock_wait_time(), std::chrono::nanoseconds(10));
    EXPECT_EQ(statistics.destination_lock_hold_time(), std::chrono::nanoseconds(16));
    EXPECT_EQ(statistics.num_generated_candidates(), 3);
    EXPECT_EQ(statistics.num_transferred_candidates(), 2);
    EXPECT_DOUBLE_EQ(statistics.communication_overhead(), 2.0 / 3.0);

    statistics.clear();
    EXPECT_EQ(statistics.num_destination_lock_acquisitions(), 0);
    EXPECT_EQ(statistics.destination_lock_wait_time(), std::chrono::nanoseconds(0));
    EXPECT_EQ(statistics.destination_lock_hold_time(), std::chrono::nanoseconds(0));
    EXPECT_EQ(statistics.num_generated_candidates(), 0);
    EXPECT_EQ(statistics.num_transferred_candidates(), 0);
    EXPECT_DOUBLE_EQ(statistics.communication_overhead(), 0.0);
}

TEST(TyrPlanningSerialized, AStarDefaultWorkerEventsRequireTraceVerbosity)
{
    const auto worker = urd::index<tyr::planning::Worker>(0);
    for (const auto verbosity : { 0, 1, 2 })
    {
        EXPECT_EQ(tyr::planning::astar_eager::DefaultEventHandler<GroundTag>(verbosity).make_worker(worker) != nullptr, verbosity >= 2);
        EXPECT_EQ(tyr::planning::astar_eager::DefaultEventHandler<LiftedTag>(verbosity).make_worker(worker) != nullptr, verbosity >= 2);
    }
}

TEST(TyrPlanningSerialized, BrfsEventHandlerClearsProgressSnapshotsOnSearchStart)
{
    auto context = create_gripper_context();
    auto node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    auto event_handler = tyr::planning::brfs::DefaultEventHandler<GroundTag>(0);
    auto statistics = tyr::planning::Statistics {};
    statistics.increment_num_generated_successors();

    event_handler.on_start_search(node);
    event_handler.on_finish_layer(0, statistics);

    ASSERT_EQ(event_handler.progress_statistics().size(), 1);
    EXPECT_EQ(event_handler.progress_statistics().snapshots().front().num_generated_successors(), 1);

    event_handler.on_start_search(node);

    EXPECT_TRUE(event_handler.progress_statistics().empty());
    EXPECT_EQ(event_handler.progress_statistics().size(), 0);

    EXPECT_EQ(event_handler.make_worker(urd::index<tyr::planning::Worker>(0)), nullptr);
    EXPECT_NE(tyr::planning::brfs::DefaultEventHandler<GroundTag>(2).make_worker(urd::index<tyr::planning::Worker>(0)), nullptr);
}

TEST(TyrPlanningSerialized, MetadataFreeSolverReportsResultStatistics)
{
    auto context = create_gripper_context();
    auto sub_result = tyr::planning::SearchResult<GroundTag> {};
    sub_result.status = tyr::planning::SearchStatus::EXHAUSTED;
    sub_result.statistics.increment_num_generated_successors();
    auto solver = ScriptedSolver(results_of(std::move(sub_result)),
                                 tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator));
    auto event_handler = tyr::planning::serialized::DefaultEventHandler<GroundTag>::create();
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.event_handler = event_handler;
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();

    const auto result = tyr::planning::serialized::find_solution(solver, options);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::EXHAUSTED);
    EXPECT_EQ(result.statistics.num_generated_successors(), 1);
    const auto& statistics = event_handler->statistics();
    ASSERT_EQ(statistics.num_subsearches(), 1);
    ASSERT_EQ(statistics.solver_statistics().size(), 1);
    EXPECT_EQ(statistics.search_statistics().front().num_generated_successors(), 1);
    EXPECT_EQ(statistics.solver_statistics().front().num_generated_successors(), 1);
}

TEST(TyrPlanningSerialized, BorrowsNoncopyableReaderAndCopiesEachCustomPayload)
{
    auto context = create_gripper_context();
    const auto start = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*context.successor_generator, start, {}, *context.state_repository, *context.axiom_evaluator);
    const auto successor = std::ranges::find_if(successors, [&](const auto& candidate) { return candidate.node().state() != start.state(); });
    ASSERT_NE(successor, successors.end());

    auto first = tyr::planning::SearchResult<GroundTag> {};
    first.status = tyr::planning::SearchStatus::SOLVED;
    first.plan = tyr::tests::make_plan<GroundTag>(start, { tyr::tests::labeled_successor<GroundTag>(*context.state_repository, *successor) });
    first.goal_node = tyr::tests::packed<GroundTag>(successor->node());
    first.statistics.increment_num_generated_successors();
    auto second = tyr::planning::SearchResult<GroundTag> {};
    second.status = tyr::planning::SearchStatus::EXHAUSTED;
    second.statistics.increment_num_generated_successors();
    auto solver = ScriptedSolver(results_of(std::move(first), std::move(second)),
                                 tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator));
    auto event_handler = std::make_shared<RecordingSerializedEventHandler<SubsearchStatistics>>();
    auto options = tyr::planning::serialized::Options<GroundTag, SubsearchStatistics> {};
    options.event_handler = event_handler;
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();

    size_t num_reads = 0;
    auto reader = [payload = std::make_unique<SubsearchStatistics>(), &solver, &options, &num_reads](
                      const ScriptedSolver& local_solver,
                      const tyr::planning::SearchResult<GroundTag>& result) mutable -> const SubsearchStatistics*
    {
        EXPECT_NE(&local_solver, &solver);
        EXPECT_EQ(local_solver.options().goal_strategy, options.subgoal_strategy);
        EXPECT_TRUE(local_solver.options().start_node.has_value());
        EXPECT_EQ(result.statistics.num_generated_successors(), 1);
        payload->sequence = ++num_reads;
        return payload.get();
    };
    static_assert(!std::copy_constructible<decltype(reader)>);

    const auto result = tyr::planning::serialized::find_solution(solver, options, std::ref(reader));

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::EXHAUSTED);
    EXPECT_EQ(result.statistics.num_generated_successors(), 2);
    EXPECT_EQ(num_reads, 2);
    const auto& payloads = event_handler->statistics.solver_statistics();
    ASSERT_EQ(payloads.size(), 2);
    EXPECT_EQ(payloads[0].sequence, 1);
    EXPECT_EQ(payloads[1].sequence, 2);
    EXPECT_EQ(event_handler->num_subsearch_starts, 2);
    EXPECT_EQ(event_handler->num_subsearch_ends, 2);
}

TEST(TyrPlanningSerialized, NullCustomPayloadPreservesTotalsAndEvents)
{
    auto context = create_gripper_context();
    auto sub_result = tyr::planning::SearchResult<GroundTag> {};
    sub_result.status = tyr::planning::SearchStatus::EXHAUSTED;
    sub_result.statistics.increment_num_generated_successors();
    auto solver = ScriptedSolver(results_of(std::move(sub_result)),
                                 tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator));
    auto event_handler = std::make_shared<RecordingSerializedEventHandler<SubsearchStatistics>>();
    auto options = tyr::planning::serialized::Options<GroundTag, SubsearchStatistics> {};
    options.event_handler = event_handler;
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();

    const auto result = tyr::planning::serialized::find_solution(
        solver,
        options,
        [](const ScriptedSolver&, const tyr::planning::SearchResult<GroundTag>&) -> const SubsearchStatistics* { return nullptr; });

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::EXHAUSTED);
    EXPECT_EQ(result.statistics.num_generated_successors(), 1);
    EXPECT_EQ(event_handler->statistics.num_subsearches(), 0);
    EXPECT_TRUE(event_handler->statistics.solver_statistics().empty());
    EXPECT_EQ(event_handler->num_search_starts, 1);
    EXPECT_EQ(event_handler->num_search_ends, 1);
    EXPECT_EQ(event_handler->num_subsearch_starts, 1);
    EXPECT_EQ(event_handler->num_subsearch_ends, 1);
}

TEST(TyrPlanningSerialized, ThrowsWhenSubgoalStrategyIsMissing)
{
    auto solver = ScriptedSolver(results_of());
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();

    EXPECT_THROW(static_cast<void>(tyr::planning::serialized::find_solution(solver, options)), std::invalid_argument);
}

TEST(TyrPlanningSerialized, ThrowsWhenGoalStrategyIsMissing)
{
    auto solver = ScriptedSolver(results_of());
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();

    EXPECT_THROW(static_cast<void>(tyr::planning::serialized::find_solution(solver, options)), std::invalid_argument);
}

TEST(TyrPlanningSerialized, ZeroSubsearchesUsesDefaultStartAndReturnsExhaustedPartialPlan)
{
    auto context = create_gripper_context();
    auto solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    solver.options().search_budget.max_time = std::chrono::steady_clock::duration::zero();
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    auto event_handler = std::make_shared<RecordingSerializedEventHandler<>>();
    options.event_handler = event_handler;
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.max_num_subsearches = 0;

    const auto result = tyr::planning::serialized::find_solution(solver, options);
    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);

    ASSERT_EQ(result.status, tyr::planning::SearchStatus::EXHAUSTED);
    ASSERT_TRUE(result.plan);
    ASSERT_TRUE(result.goal_node);
    EXPECT_TRUE(result.plan.value().empty());
    EXPECT_EQ(tyr::tests::built_state(result.plan.value().start_node()).pack(), tyr::tests::built_state(initial_node).pack());
    EXPECT_EQ(result.plan.value().start_node().metric(), initial_node.metric());
    EXPECT_EQ(result.goal_node.value(), tyr::tests::packed<GroundTag>(initial_node));
    EXPECT_EQ(event_handler->num_search_starts, 1);
    EXPECT_EQ(event_handler->num_search_ends, 1);
    EXPECT_EQ(event_handler->num_subsearch_starts, 0);
    EXPECT_EQ(event_handler->num_subsearch_ends, 0);
}

TEST(TyrPlanningSerialized, ZeroSubsearchesReturnsSolvedForSatisfiedStart)
{
    auto context = create_gripper_context();
    auto solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<SatisfiedGoalStrategy>();
    options.max_num_subsearches = 0;
    options.max_time = std::chrono::steady_clock::duration::zero();

    const auto result = tyr::planning::serialized::find_solution(solver, options);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::SOLVED);
    ASSERT_TRUE(result.plan);
    EXPECT_TRUE(result.plan.value().empty());
}

TEST(TyrPlanningSerialized, ZeroSubsearchesReturnsUnsolvableForStaticGoal)
{
    auto context = create_gripper_context();
    auto solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<StaticallyImpossibleGoalStrategy>();
    options.max_num_subsearches = 0;
    options.max_time = std::chrono::steady_clock::duration::zero();

    const auto result = tyr::planning::serialized::find_solution(solver, options);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::UNSOLVABLE);
    EXPECT_FALSE(result.plan);
    EXPECT_FALSE(result.goal_node);
}

TEST(TyrPlanningSerialized, ZeroSubsearchesMaterializesCompatibleForeignStart)
{
    auto context = create_gripper_context();
    auto foreign = make_worker_context(context);
    const auto foreign_start = tyr::tests::packed_initial_node(*foreign.state_repository, *foreign.axiom_evaluator, 7);
    auto solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.start_node = foreign_start;
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.max_num_subsearches = 0;

    const auto result = tyr::planning::serialized::find_solution(solver, options);

    ASSERT_TRUE(result.plan);
    EXPECT_EQ(&result.plan.value().start_node().context(), context.state_repository.get());
    EXPECT_NE(&result.plan.value().start_node().context(), &foreign_start.context());
    EXPECT_EQ(result.plan.value().start_node().metric(), 7);
}

TEST(TyrPlanningSerialized, RejectsStartFromDifferentTaskBeforeZeroSubsearchShortcut)
{
    auto context = create_gripper_context();
    auto other_context = create_gripper_context();
    auto solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.start_node = tyr::tests::packed<GroundTag>(tyr::tests::owned_initial_node(*other_context.state_repository, *other_context.axiom_evaluator));
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.max_num_subsearches = 0;

    EXPECT_THROW(static_cast<void>(tyr::planning::serialized::find_solution(solver, options)), std::invalid_argument);
}

TEST(TyrPlanningSerialized, RejectsNaNStartMetricBeforeZeroSubsearchShortcut)
{
    auto context = create_gripper_context();
    auto solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.start_node = tyr::tests::packed_initial_node(*context.state_repository, *context.axiom_evaluator, std::numeric_limits<ygg::float_t>::quiet_NaN());
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.max_num_subsearches = 0;

    EXPECT_THROW(static_cast<void>(tyr::planning::serialized::find_solution(solver, options)), std::runtime_error);
}

TEST(TyrPlanningSerialized, RejectsNonFiniteSubplanMetrics)
{
    auto context = create_gripper_context();
    const auto start = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*context.successor_generator, start, {}, *context.state_repository, *context.axiom_evaluator);
    ASSERT_FALSE(successors.empty());

    auto sub_result = tyr::planning::SearchResult<GroundTag> {};
    sub_result.status = tyr::planning::SearchStatus::SOLVED;
    sub_result.goal_node = tyr::tests::packed<GroundTag>(successors.front().node());
    sub_result.plan =
        tyr::tests::make_plan<GroundTag>(tyr::tests::node_of_state<GroundTag>(tyr::tests::built_state(start), std::numeric_limits<ygg::float_t>::infinity()),
                                         { tyr::tests::labeled_successor<GroundTag>(*context.state_repository, successors.front()) });

    auto solver = ScriptedSolver(results_of(std::move(sub_result)),
                                 tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator));
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.max_num_subsearches = 1;

    EXPECT_THROW(static_cast<void>(tyr::planning::serialized::find_solution(solver, options)), std::runtime_error);
}

TEST(TyrPlanningSerialized, ExpiredBudgetDoesNotStartSubsearch)
{
    auto context = create_gripper_context();
    auto solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    solver.options().search_budget.max_time = std::chrono::steady_clock::duration::zero();
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    auto event_handler = std::make_shared<RecordingSerializedEventHandler<>>();
    options.event_handler = event_handler;
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();

    const auto result = tyr::planning::serialized::find_solution(solver, options);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::OUT_OF_TIME);
    EXPECT_EQ(event_handler->num_search_starts, 1);
    EXPECT_EQ(event_handler->num_search_ends, 1);
    EXPECT_EQ(event_handler->num_subsearch_starts, 0);
    EXPECT_EQ(event_handler->num_subsearch_ends, 0);
}

TEST(TyrPlanningSerialized, SlowSubsearchStartDoesNotRegrantNestedBudget)
{
    auto context = create_gripper_context();
    auto solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    auto event_handler = std::make_shared<RecordingSerializedEventHandler<>>();
    event_handler->start_subsearch_delay = std::chrono::milliseconds(110);
    options.event_handler = event_handler;
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.max_num_subsearches = 1;
    options.max_time = std::chrono::milliseconds(100);
    solver.options().search_budget.max_num_states = 1;

    const auto result = tyr::planning::serialized::find_solution(solver, options);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::OUT_OF_TIME);
    EXPECT_EQ(event_handler->num_subsearch_starts, 1);
    EXPECT_EQ(event_handler->num_subsearch_ends, 1);
}

TEST(TyrPlanningSerialized, SlowArityStartDoesNotRegrantNestedBudget)
{
    auto context = create_gripper_context();
    auto brfs_solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    auto event_handler = std::make_shared<RecordingIwEventHandler>();
    event_handler->start_arity_delay = std::chrono::milliseconds(110);
    auto options = tyr::planning::iw::Options<GroundTag> {};
    options.event_handler = event_handler;
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.search_budget.max_num_states = 1;
    options.search_budget.max_time = std::chrono::milliseconds(100);

    const auto result = tyr::planning::iw::find_solution(brfs_solver, 0, options);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::OUT_OF_TIME);
    EXPECT_EQ(event_handler->num_arity_starts, 1);
    EXPECT_EQ(event_handler->num_arity_ends, 1);
}

TEST(TyrPlanningSerialized, IwDeadlineStopsBeforeStartingAnotherWidth)
{
    auto context = create_gripper_context();
    auto brfs_solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        {}
    };
    brfs_solver.options().pruning_strategy = std::make_shared<AlwaysPruningStrategy>();
    auto event_handler = std::make_shared<RecordingIwEventHandler>(std::chrono::milliseconds(10));
    auto options = tyr::planning::iw::Options<GroundTag> {};
    options.event_handler = event_handler;
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.search_budget.max_time = std::chrono::milliseconds(1);

    const auto result = tyr::planning::iw::find_solution(brfs_solver, 1, options);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::OUT_OF_TIME);
    EXPECT_EQ(event_handler->num_search_starts, 1);
    EXPECT_EQ(event_handler->num_search_ends, 1);
    EXPECT_EQ(event_handler->num_arity_starts, 1);
    EXPECT_EQ(event_handler->num_arity_ends, 1);
}

TEST(TyrPlanningSerialized, SiwUsesUnderlyingBrfsBudgetBeforeStartingIw)
{
    auto context = create_gripper_context();
    auto brfs_options = tyr::planning::brfs::Options<GroundTag> {};
    brfs_options.search_budget.max_time = std::chrono::steady_clock::duration::zero();
    auto brfs_solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator),
        brfs_options
    };
    auto iw_solver = tyr::planning::iw::Solver<GroundTag> { std::move(brfs_solver), 1, {} };
    auto iw_event_handler = std::make_shared<RecordingIwEventHandler>();
    iw_solver.options().event_handler = iw_event_handler;

    const auto result = tyr::planning::siw::find_solution(iw_solver);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::OUT_OF_TIME);
    EXPECT_EQ(iw_event_handler->num_search_starts, 0);
    EXPECT_EQ(iw_event_handler->num_search_ends, 0);
    EXPECT_EQ(iw_event_handler->num_arity_starts, 0);
    EXPECT_EQ(iw_event_handler->num_arity_ends, 0);
}

TEST(TyrPlanningSerialized, FinalGoalUsesNormalizedStartAsStableSeed)
{
    auto context = create_gripper_context();
    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*context.successor_generator, initial_node, {}, *context.state_repository, *context.axiom_evaluator);
    const auto successor_it = std::ranges::find_if(successors, [&](const auto& successor) { return successor.node().state() != initial_node.state(); });
    ASSERT_NE(successor_it, successors.end());

    auto sub_result = tyr::planning::SearchResult<GroundTag> {};
    sub_result.status = tyr::planning::SearchStatus::SOLVED;
    sub_result.goal_node = tyr::tests::packed<GroundTag>(successor_it->node());
    sub_result.plan = tyr::tests::make_plan<GroundTag>(initial_node, { tyr::tests::labeled_successor<GroundTag>(*context.state_repository, *successor_it) });

    auto solver = ScriptedSolver(results_of(std::move(sub_result)),
                                 tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator));
    auto foreign = make_worker_context(context);
    auto goal_strategy = std::make_shared<TrackingGoalStrategy>();
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.start_node = tyr::tests::packed<GroundTag>(tyr::tests::owned_initial_node(*foreign.state_repository, *foreign.axiom_evaluator));
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = goal_strategy;
    options.max_num_subsearches = 1;

    const auto result = tyr::planning::serialized::find_solution(solver, options);

    EXPECT_EQ(result.status, tyr::planning::SearchStatus::EXHAUSTED);
    EXPECT_EQ(goal_strategy->num_static_calls, 1);
    ASSERT_EQ(goal_strategy->seed_repositories.size(), 2);
    EXPECT_EQ(goal_strategy->seed_repositories[0], context.state_repository.get());
    EXPECT_EQ(goal_strategy->seed_repositories[1], goal_strategy->seed_repositories[0]);
    EXPECT_EQ(goal_strategy->seed_indices[0], tyr::tests::built_state(initial_node).pack().index());
    EXPECT_EQ(goal_strategy->seed_indices[1], goal_strategy->seed_indices[0]);
}

TEST(TyrPlanningSerialized, BrfsWrapperMatchesDirectBrfs)
{
    auto direct_context = create_gripper_context();
    auto serialized_context = create_gripper_context();

    auto direct_options = tyr::planning::brfs::Options<GroundTag> {};
    direct_options.event_handler = tyr::planning::brfs::DefaultEventHandler<GroundTag>::create();
    const auto direct_result = tyr::planning::brfs::find_solution(
        *tyr::tests::deterministic_environment(direct_context.successor_generator, direct_context.state_repository, direct_context.axiom_evaluator),
        direct_options);

    auto brfs_solver = tyr::planning::brfs::Solver<GroundTag> {
        tyr::tests::deterministic_environment(serialized_context.successor_generator, serialized_context.state_repository, serialized_context.axiom_evaluator),
        tyr::planning::brfs::Options<GroundTag> {}
    };
    brfs_solver.options().event_handler = tyr::planning::brfs::DefaultEventHandler<GroundTag>::create();

    auto serialized_options = tyr::planning::serialized::Options<GroundTag> {};
    const auto event_handler = tyr::planning::serialized::DefaultEventHandler<GroundTag>::create();
    serialized_options.event_handler = event_handler;
    serialized_options.subgoal_strategy = tyr::planning::SerializedGoalStrategy<GroundTag>::create(serialized_context.task);
    serialized_options.goal_strategy = tyr::planning::ConjunctiveGoalStrategy<GroundTag>::create(serialized_context.axiom_evaluator);

    auto serialized_solver = tyr::planning::serialized::Solver<GroundTag, decltype(brfs_solver)> { std::move(brfs_solver), serialized_options };
    const auto serialized_result = serialized_solver.solve();

    ASSERT_EQ(direct_result.status, tyr::planning::SearchStatus::SOLVED);
    ASSERT_TRUE(direct_result.plan);
    ASSERT_EQ(serialized_result.status, tyr::planning::SearchStatus::SOLVED);
    ASSERT_TRUE(serialized_result.plan);

    EXPECT_FALSE(serialized_result.plan.value().empty());
    EXPECT_EQ(serialized_result.plan.value().length(), direct_result.plan.value().length());
    EXPECT_EQ(serialized_result.plan.value().cost(), direct_result.plan.value().cost());
    EXPECT_GE(event_handler->statistics().num_subsearches(), 1);
    EXPECT_EQ(event_handler->statistics().search_statistics().size(), event_handler->statistics().num_subsearches());
    EXPECT_EQ(event_handler->statistics().solver_statistics().size(), event_handler->statistics().num_subsearches());
}

TEST(TyrPlanningSerialized, DetectsRepeatedSubgoalState)
{
    auto context = create_gripper_context();
    auto start_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    auto successors = tyr::tests::OwnedSuccessorBuilderViewList<GroundTag> {};
    tyr::tests::get_labeled_successor_nodes(*context.successor_generator, start_node, {}, *context.state_repository, *context.axiom_evaluator, successors);
    ASSERT_FALSE(successors.empty());

    const auto first_labeled_succ_node_it =
        std::find_if(successors.begin(),
                     successors.end(),
                     [&](const auto& labeled_succ_node)
                     { return tyr::tests::built_state(labeled_succ_node.node()).pack().index() != tyr::tests::built_state(start_node).pack().index(); });
    ASSERT_NE(first_labeled_succ_node_it, successors.end());
    const auto& first_labeled_succ_node = *first_labeled_succ_node_it;
    const auto first_goal_node = first_labeled_succ_node.node();
    const auto second_start_node = tyr::tests::node_of_state<GroundTag>(tyr::tests::built_state(first_goal_node), 0);
    const auto repeated_start_node = tyr::tests::node_of_state<GroundTag>(tyr::tests::built_state(start_node), 1);

    auto first_subresult = tyr::planning::SearchResult<GroundTag> {};
    first_subresult.status = tyr::planning::SearchStatus::SOLVED;
    first_subresult.statistics.increment_num_generated_successors();
    first_subresult.statistics.increment_num_pruned();
    first_subresult.statistics.set_num_registered_states(20);
    first_subresult.statistics.set_state_storage_memory_usage(100);
    first_subresult.statistics.set_action_bindings_memory_usage(10);
    first_subresult.statistics.set_predicate_bindings_memory_usage(40);
    first_subresult.statistics.set_axiom_bindings_memory_usage(5);
    first_subresult.statistics.set_function_bindings_memory_usage(80);
    first_subresult.goal_node = tyr::tests::packed<GroundTag>(first_goal_node);
    first_subresult.plan =
        tyr::tests::make_plan<GroundTag>(start_node, { tyr::tests::labeled_successor<GroundTag>(*context.state_repository, first_labeled_succ_node) });

    auto second_subresult = tyr::planning::SearchResult<GroundTag> {};
    second_subresult.status = tyr::planning::SearchStatus::SOLVED;
    second_subresult.statistics.increment_num_generated_successors();
    second_subresult.statistics.increment_num_expanded();
    second_subresult.statistics.set_num_registered_states(30);
    second_subresult.statistics.set_state_storage_memory_usage(90);
    second_subresult.statistics.set_action_bindings_memory_usage(15);
    second_subresult.statistics.set_predicate_bindings_memory_usage(35);
    second_subresult.statistics.set_axiom_bindings_memory_usage(7);
    second_subresult.statistics.set_function_bindings_memory_usage(70);
    second_subresult.goal_node = tyr::tests::packed<GroundTag>(repeated_start_node);
    second_subresult.plan =
        tyr::tests::make_plan<GroundTag>(second_start_node,
                                         { tyr::tests::labeled_successor<GroundTag>(*context.state_repository,
                                                                                    tyr::tests::label_binding(first_labeled_succ_node.label()),
                                                                                    repeated_start_node) });

    auto solver = ScriptedSolver(results_of(std::move(first_subresult), std::move(second_subresult)),
                                 tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator));

    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.event_handler = tyr::planning::serialized::DefaultEventHandler<GroundTag>::create();
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();

    const auto result = tyr::planning::serialized::find_solution(solver, options);

    ASSERT_EQ(result.status, tyr::planning::SearchStatus::CYCLE);
    ASSERT_TRUE(result.plan);
    ASSERT_TRUE(result.cycle_range);
    EXPECT_FALSE(result.plan.value().empty());
    EXPECT_EQ(result.plan.value().length(), 2);
    EXPECT_EQ(result.plan.value().cost(), 2);
    EXPECT_EQ(result.cycle_range.value().first, 0);
    EXPECT_EQ(result.cycle_range.value().second, 2);
    EXPECT_EQ(result.statistics.num_generated_successors(), 2);
    EXPECT_EQ(result.statistics.num_expanded(), 1);
    EXPECT_EQ(result.statistics.num_pruned(), 1);
    EXPECT_EQ(result.statistics.num_registered_states(), 30);
    EXPECT_EQ(result.statistics.state_storage_memory_usage(), 100);
    EXPECT_EQ(result.statistics.action_bindings_memory_usage(), 15);
    EXPECT_EQ(result.statistics.predicate_bindings_memory_usage(), 40);
    EXPECT_EQ(result.statistics.axiom_bindings_memory_usage(), 7);
    EXPECT_EQ(result.statistics.function_bindings_memory_usage(), 80);
}

TEST(TyrPlanningSerialized, DetectsCycleUsingCanonicalSubplanStateIdentity)
{
    auto context = create_gripper_context();
    const auto initial_node = tyr::tests::owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*context.successor_generator, initial_node, {}, *context.state_repository, *context.axiom_evaluator);
    const auto successor_it =
        std::ranges::find_if(successors,
                             [&](const auto& successor)
                             { return tyr::tests::built_state(successor.node()).pack().index() != tyr::tests::built_state(initial_node).pack().index(); });
    ASSERT_NE(successor_it, successors.end());
    const auto& successor = *successor_it;

    auto foreign = make_worker_context(context);
    const auto foreign_start = tyr::tests::owned_initial_node(*foreign.state_repository, *foreign.axiom_evaluator);
    ASSERT_EQ(tyr::tests::built_state(foreign_start).pack().index(), tyr::tests::built_state(initial_node).pack().index());
    ASSERT_NE(&foreign_start.context(), &initial_node.context());
    const auto foreign_successor_state = foreign.state_repository->share(foreign.state_repository->insert(tyr::tests::built_state(successor.node())));
    ASSERT_NE(&foreign_successor_state.context(), &successor.node().context());

    const auto first_goal = tyr::tests::node_of_state<GroundTag>(foreign_successor_state, 1);
    auto first_subresult = tyr::planning::SearchResult<GroundTag> {};
    first_subresult.status = tyr::planning::SearchStatus::SOLVED;
    first_subresult.goal_node = tyr::tests::packed<GroundTag>(first_goal);
    first_subresult.plan = tyr::tests::make_plan<GroundTag>(
        foreign_start,
        { tyr::tests::labeled_successor<GroundTag>(*foreign.state_repository, tyr::tests::label_binding(successor.label()), first_goal) });

    const auto second_start = tyr::tests::node_of_state<GroundTag>(tyr::tests::built_state(first_goal), 0);
    const auto second_goal = tyr::tests::node_of_state<GroundTag>(tyr::tests::built_state(foreign_start), 1);
    auto second_subresult = tyr::planning::SearchResult<GroundTag> {};
    second_subresult.status = tyr::planning::SearchStatus::SOLVED;
    second_subresult.goal_node = tyr::tests::packed<GroundTag>(second_goal);
    second_subresult.plan = tyr::tests::make_plan<GroundTag>(
        second_start,
        { tyr::tests::labeled_successor<GroundTag>(*foreign.state_repository, tyr::tests::label_binding(successor.label()), second_goal) });

    auto solver = ScriptedSolver(results_of(std::move(first_subresult), std::move(second_subresult)),
                                 tyr::tests::deterministic_environment(context.successor_generator, context.state_repository, context.axiom_evaluator));
    auto options = tyr::planning::serialized::Options<GroundTag> {};
    options.start_node = tyr::tests::packed<GroundTag>(foreign_start);
    options.subgoal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.goal_strategy = std::make_shared<NeverSatisfiedGoalStrategy>();
    options.max_num_subsearches = 2;

    const auto result = tyr::planning::serialized::find_solution(solver, options);

    ASSERT_EQ(result.status, tyr::planning::SearchStatus::CYCLE);
    ASSERT_TRUE(result.plan);
    ASSERT_TRUE(result.cycle_range);
    EXPECT_EQ(tyr::tests::built_state(result.plan.value().start_node()).pack(), tyr::tests::built_state(initial_node).pack());
    EXPECT_EQ(result.plan.value().length(), 2);
    EXPECT_EQ(tyr::tests::built_state(result.plan.value().successors()[0].node()).pack(), tyr::tests::built_state(successor.node()).pack());
    EXPECT_EQ(tyr::tests::built_state(result.plan.value().successors()[1].node()).pack(), tyr::tests::built_state(initial_node).pack());
    EXPECT_EQ(result.cycle_range.value(), (std::pair<size_t, size_t> { 0, 2 }));
}

}
