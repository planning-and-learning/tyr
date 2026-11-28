/*
 * Copyright (C) 2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_CONCEPTS_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_CONCEPTS_HPP_

#include "tyr/planning/environments/deterministic/algorithms/search_space/search_node.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/worker_state_index.hpp"
#include "tyr/planning/successors/successor_generator.hpp"

#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <span>
#include <type_traits>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::planning::detail
{

enum class AcceptanceResult : uint8_t
{
    QUEUED,
    DISCARDED,
    TERMINAL,
};

template<typename Policy>
using OptionsT = typename Policy::Options;

template<typename Policy>
using SearchTagT = typename Policy::SearchTag;

template<typename Policy>
using SearchNodeT = typename Policy::SearchNode;

template<typename Policy>
using SuccessorMetadataT = typename Policy::SuccessorMetadata;

template<typename Policy>
using EventHandlerPtrT = typename Policy::EventHandlerPtr;

template<typename Policy>
using WorkerEventHandlerPtrT = typename Policy::WorkerEventHandlerPtr;

template<typename Engine>
using RoutedSuccessorT = typename Engine::RoutedSuccessor;

template<typename T, typename Kind>
concept SearchPolicyConcept = TaskKind<Kind> && requires {
    typename std::bool_constant<T::supports_priority_layer_synchronization>;
    requires SearchKind<SearchTagT<T>>;
} && std::constructible_from<T, Heuristic<Kind>&, const OptionsT<T>&> && requires(T& policy, const T& const_policy, urd::index<Worker> worker, urd::index<State<Kind>> state, ygg::float_t value, const SearchNodeT<T>& const_search_node, const NodeBuilderView<Kind>& node, const typename T::PoppedEntry& entry, ActionBindingView<Kind> action, const EventHandlerPtrT<T>& event_handler) {
    { T::terminate_on_goal } -> std::convertible_to<bool>;
    { policy.initialize_start(state, value, value) } -> std::same_as<SearchNodeT<T>&>;
    { const_policy.get_start_priority() } -> std::same_as<ygg::float_t>;
    { policy.open_start(state, const_search_node) } -> std::same_as<void>;
    { const_policy.empty() } -> std::convertible_to<bool>;
    { policy.pop() } -> std::same_as<typename T::PoppedEntry>;
    { const_policy.should_discard(entry, value) } -> std::convertible_to<bool>;
    { policy.get_search_node(state) } -> std::same_as<SearchNodeT<T>&>;
    { const_policy.make_successor_metadata(worker, node, action) } -> std::same_as<SuccessorMetadataT<T>>;
    { const_policy.get_search_nodes() } -> std::same_as<const urd::Store<urd::sequence<SearchNodeT<T>>, urd::stable_refs>&>;
} && (!T::supports_priority_layer_synchronization || requires(const T& policy, const OptionsT<T>& options) {
                                  { T::synchronize_priority_layers(options) } -> std::convertible_to<bool>;
                                  { policy.get_min_priority() } -> std::same_as<ygg::float_t>;
                                  { policy.get_num_open_entries() } -> std::same_as<size_t>;
                              });

template<typename T, typename Kind>
concept StateRoutingPolicyConcept = TaskKind<Kind> && std::constructible_from<T, uint64_t> && requires {
    typename std::bool_constant<T::uses_owner_repositories>;
} && requires(urd::index<State<Kind>> state, urd::index<Worker> worker, size_t num_workers, typename T::PreparedTarget prepared) {
    { T::search_node_divisor(num_workers) } -> std::same_as<size_t>;
    { T::search_node_index(state, worker, num_workers) } -> std::same_as<urd::index<State<Kind>>>;
    { prepared.owner } -> std::same_as<urd::index<Worker>&>;
    { prepared.node } -> std::same_as<NodeBuilder<Kind>&>;
};

template<typename T, typename Kind, typename SearchPolicy>
concept ExecutionPolicyConcept =
    TaskKind<Kind> && SearchPolicyConcept<SearchPolicy, Kind> && std::constructible_from<T, uint64_t>
    && requires { requires std::same_as<SearchTagT<T>, SearchTagT<SearchPolicy>>; } && std::default_initializable<typename T::WorkerState>
    && requires(T& policy,
                const T& const_policy,
                const OptionsT<SearchPolicy>& options,
                urd::index<State<Kind>> state,
                urd::index<Worker> worker,
                size_t num_workers,
                ygg::float_t value,
                std::optional<std::chrono::steady_clock::time_point> deadline,
                ygg::uint_t max_num_states) {
           { T::validate(options) } -> std::same_as<void>;
           { T::num_workers(options) } -> std::same_as<size_t>;
           { T::search_node_index(state, worker, num_workers) } -> std::same_as<urd::index<State<Kind>>>;
           { policy.initialize_best_h(value) } -> std::same_as<void>;
           {
               policy.improve_best_h(value, [] {})
           } -> std::convertible_to<bool>;
           { policy.start(deadline, value, options) } -> std::same_as<void>;
           { const_policy.running() } -> std::convertible_to<bool>;
           { const_policy.timed_out() } -> std::convertible_to<bool>;
           { const_policy.incumbent_cost() } -> std::same_as<ygg::float_t>;
           { const_policy.status() } -> std::same_as<SearchStatus>;
           { const_policy.goal() } -> std::same_as<std::optional<WorkerStateIndex<Kind>>>;
           { const_policy.exception() } -> std::same_as<std::exception_ptr>;
           { policy.reserve_state(max_num_states) } -> std::convertible_to<bool>;
       };

template<typename T, typename WorkerData, typename Kind, typename SearchPolicy>
concept WorkerPolicyConcept = TaskKind<Kind> && SearchPolicyConcept<SearchPolicy, Kind>
                              && requires(T& policy, urd::index<Worker> worker, WorkerStateIndex<Kind> goal, const OptionsT<SearchPolicy>& options) {
                                     { policy.size() } -> std::same_as<size_t>;
                                     { policy.get(worker) } -> std::same_as<WorkerData&>;
                                     {
                                         policy.for_each([](WorkerData&) {})
                                     } -> std::same_as<void>;
                                     {
                                         policy.reconstruct_solution(goal, options)
                                     } -> std::same_as<std::pair<OwnedPlanBuilderView<DeterministicTag, Kind>, OwnedNodeRecordView<Kind>>>;
                                 };

template<SearchKind Search,
         TaskKind Kind,
         SearchPolicyConcept<Kind> SearchPolicy,
         ExecutionPolicyConcept<Kind, SearchPolicy> ExecutionPolicy,
         typename WorkerData>
class WorkerPolicy;

}

#endif
