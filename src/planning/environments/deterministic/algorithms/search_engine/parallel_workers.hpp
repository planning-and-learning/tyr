// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PARALLEL_WORKERS_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PARALLEL_WORKERS_HPP_

#include "engine.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_space/parallel.hpp"
#include "tyr/planning/strategies/goal.hpp"
#include "tyr/planning/strategies/pruning.hpp"

#include <cassert>
#include <cstddef>
#include <fmt/format.h>
#include <memory>
#include <span>
#include <stdexcept>
#include <string_view>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

/// The workers of a parallel search in this process.
namespace tyr::planning::detail
{

/// The worker a heuristic or strategy made of itself. Throws std::invalid_argument if it made none: a user's own may not
/// support parallel search.
template<typename T>
std::shared_ptr<T> require_worker(std::string_view what, std::shared_ptr<T> worker)
{
    if (!worker)
        throw std::invalid_argument(fmt::format("Parallel search {} does not support worker construction.", what));
    return worker;
}

template<TaskKind Kind, SearchPolicyConcept<Kind> SearchPolicy, ExecutionPolicyConcept<Kind, SearchPolicy> ExecutionPolicy, typename WorkerData>
class WorkerPolicy<ParallelSearch, Kind, SearchPolicy, ExecutionPolicy, WorkerData>
{
public:
    WorkerPolicy(const Environment<DeterministicTag, Kind>& environment,
                 Heuristic<Kind>& heuristic,
                 const OptionsT<SearchPolicy>& options,
                 const EventHandlerPtrT<SearchPolicy>& event_handler) :
        m_caller_state_repository(environment.state_repository().get())
    {
        auto& state_repository = *environment.state_repository();
        auto& axiom_evaluator = *environment.axiom_evaluator();
        auto& successor_generator = *environment.successor_generator();
        const auto num_workers = ExecutionPolicy::num_workers(options);
        constexpr auto uses_owner_repositories = ExecutionPolicy::uses_owner_repositories;
        if constexpr (uses_owner_repositories)
        {
            m_owner_state_repositories.reserve(num_workers);
            for (size_t i = 0; i < num_workers; ++i)
                m_owner_state_repositories.push_back(StateRepository<Kind>::create(state_repository.task()));
        }

        m_workers.reserve(num_workers);

        auto pruning_strategy = options.pruning_strategy ? options.pruning_strategy : PruningStrategy<Kind>::create();
        auto goal_strategy = options.goal_strategy ? options.goal_strategy : ConjunctiveGoalStrategy<Kind>::create(environment.axiom_evaluator());
        auto root_state_repository = uses_owner_repositories ? m_owner_state_repositories.front() : environment.state_repository();
        m_workers.push_back(std::make_unique<WorkerData>(urd::index<Worker>(0),
                                                         std::move(root_state_repository),
                                                         environment.axiom_evaluator(),
                                                         environment.successor_generator(),
                                                         borrowed(heuristic),
                                                         num_workers,
                                                         options,
                                                         pruning_strategy,
                                                         goal_strategy,
                                                         make_worker_event_handler(event_handler, urd::index<Worker>(0))));

        for (size_t i = 1; i < num_workers; ++i)
        {
            const auto index = urd::index<Worker>(static_cast<ygg::uint_t>(i));
            auto worker_state_repository = uses_owner_repositories ? m_owner_state_repositories[i] : state_repository.make_worker(StorageSharing::SHARED);
            m_workers.push_back(std::make_unique<WorkerData>(index,
                                                             std::move(worker_state_repository),
                                                             axiom_evaluator.make_worker(),
                                                             successor_generator.make_worker(),
                                                             require_worker("heuristic", heuristic.make_worker()),
                                                             num_workers,
                                                             options,
                                                             require_worker("pruning strategy", pruning_strategy->make_worker(index)),
                                                             require_worker("goal strategy", goal_strategy->make_worker(index)),
                                                             make_worker_event_handler(event_handler, index)));
        }

        if constexpr (uses_owner_repositories)
        {
            // Storage is concurrent, but every sender needs private backend scratch for each owner.
            for (size_t sender = 0; sender < num_workers; ++sender)
            {
                auto& registration_repositories = m_workers[sender]->registration_repositories;
                registration_repositories.reserve(num_workers);
                for (size_t owner = 0; owner < num_workers; ++owner)
                {
                    registration_repositories.push_back(sender == owner ? m_owner_state_repositories[owner] :
                                                                          m_owner_state_repositories[owner]->make_worker(StorageSharing::SHARED));
                }
            }
        }
    }

    [[nodiscard]] size_t size() const noexcept { return m_workers.size(); }

    [[nodiscard]] StateRepository<Kind>& caller_state_repository() const noexcept { return *m_caller_state_repository; }

    WorkerData& get(urd::index<Worker> index) noexcept
    {
        const auto value = static_cast<size_t>(static_cast<ygg::uint_t>(index.value));
        assert(value < m_workers.size());
        return *m_workers[value];
    }

    template<typename Callback>
    void for_each(Callback callback)
    {
        for (auto& worker : m_workers)
            callback(*worker);
    }

    std::pair<OwnedPlanBuilderView<DeterministicTag, Kind>, OwnedNodeBuilderView<Kind>> reconstruct_solution(WorkerStateIndex<Kind> goal,
                                                                                                             const OptionsT<SearchPolicy>& options)
    {
        auto views = urd::Store<urd::sequence<WorkerSearchSpaceView<Kind, SearchNodeT<SearchPolicy>>>> {};
        views.reserve(size());
        const auto state_index_divisor = ExecutionPolicy::search_node_divisor(options);
        for_each(
            [&](auto& worker)
            {
                views.push_back(WorkerSearchSpaceView<Kind, SearchNodeT<SearchPolicy>> {
                    worker.environment,
                    worker.search_nodes,
                    state_index_divisor,
                });
            });

        auto plan =
            PlanReconstructionPolicy<ParallelSearch>::extract_total_ordered_plan(goal,
                                                                                 std::span<const WorkerSearchSpaceView<Kind, SearchNodeT<SearchPolicy>>>(views),
                                                                                 *m_caller_state_repository,
                                                                                 options.cost_mode);
        auto owned = OwnedPlanBuilderView<DeterministicTag, Kind>(std::move(plan), m_caller_state_repository);
        auto goal_node = OwnedNodeBuilderView<Kind>(keyed_node<Kind>(owned.goal_node()), m_caller_state_repository);
        return { std::move(owned), std::move(goal_node) };
    }

private:
    StateRepository<Kind>* m_caller_state_repository;
    urd::Store<urd::sequence<StateRepositoryPtr<Kind>>> m_owner_state_repositories;
    urd::Store<urd::sequence<std::unique_ptr<WorkerData>>> m_workers;
};

}

#endif
