// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ENVIRONMENT_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ENVIRONMENT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <concepts>
#include <functional>
#include <type_traits>
#include <vector>

namespace tyr::planning
{

/// A callback over successors of type S: it returns nothing (the enumeration continues) or whether to continue.
template<typename V, typename S>
concept SuccessorVisitor =
    std::invocable<const V&, S&> && (std::same_as<std::invoke_result_t<const V&, S&>, void> || std::same_as<std::invoke_result_t<const V&, S&>, bool>);

/// Without interning: the labeled node of a deterministic successor, its label and its node taken (its node's metric
/// its state's, read through `repository`: closed under the axioms by AxiomEvaluator::extend, registered nowhere), so it
/// stays valid after the callback that received the successor. The successor is consumed.
template<TaskKind Kind>
LabeledNodeBuilder<Kind> labeled_node(SuccessorBuilder<DeterministicTag, Kind>& successor, const StateRepository<Kind>& repository);

/// The deterministic environment: nature does nothing, a transition has one successor state (a task without oneof and
/// probabilistic effects, temporal ones included). It generates; the steps on a successor are its services'
/// (StateRepository::find and insert, AxiomEvaluator::extend, SuccessorGenerator::applicable).
template<TaskKind Kind>
class Environment<DeterministicTag, Kind>
{
public:
    /// Over the three services, each kept alive. Throws std::invalid_argument, naming the environment and the feature,
    /// unless the environment gives the task its exact successors (supports), or where the services are not of one task.
    Environment(SuccessorGeneratorPtr<Kind> successor_generator, StateRepositoryPtr<Kind> state_repository, AxiomEvaluatorPtr<Kind> axiom_evaluator);

    /// Every step at once: the successors of `node` (of the repository) that can happen, as labeled nodes, their states
    /// closed under the axioms. With `insert` (the default) the states are registered and the labels interned; without,
    /// nothing is: the states stay builders and a borrowed label a transition of the labeled node's own.
    std::vector<OwnedLabeledNodeBuilderView<Kind>> successors(const NodeBuilderView<Kind>& node, bool insert = true);

    /// Calls `visit` with each successor of `node` that `options` let through: its applicable action bindings, then, in a
    /// temporal task, the end of each open action and the next timed initial literals, where they can happen. Nothing is
    /// closed under the axioms, registered or interned; its label is borrowed, valid during the call (insert keeps it). The
    /// successor is one reused across the transitions, which `visit` may take (its state by moving its handle), its parent
    /// the node's state. A `visit` that returns nothing continues; one that returns false stops. Whether every transition
    /// was visited. Not reentrant for the same generator.
    template<SuccessorVisitor<SuccessorBuilder<DeterministicTag, Kind>> Visit>
    bool for_each_successor(const NodeBuilderView<Kind>& node, const Visit& visit, const SuccessorOptions<Kind>& options = {})
    {
        if constexpr (std::same_as<std::invoke_result_t<const Visit&, SuccessorBuilder<DeterministicTag, Kind>&>, void>)
        {
            const auto continuing = [&visit](SuccessorBuilder<DeterministicTag, Kind>& successor)
            {
                std::invoke(visit, successor);
                return true;
            };
            return enumerate(node, std::cref(continuing), options);
        }
        else
        {
            return enumerate(node, std::cref(visit), options);
        }
    }

    /// The successor of `node` by one known transition, without enumerating the node (a plan replayed, a chosen action
    /// applied): `transition` borrowed (TransitionLabel) or stored (TransitionVariantView, or a labeled node's label that is). Its state is a builder of the
    /// repository's pool, its parent the node's state; none where the transition cannot happen. Nothing is closed under
    /// the axioms or registered.
    template<typename Transition>
    std::optional<SuccessorBuilder<DeterministicTag, Kind>> successor(const NodeBuilderView<Kind>& node, const Transition& transition);

    /// As successor, its happening's temporal network recorded into `recorder` (a plan's schedule: schedule_plan).
    template<typename Transition>
    std::optional<SuccessorBuilder<DeterministicTag, Kind>> successor(const NodeBuilderView<Kind>& node, const Transition& transition, ScheduleRecorder& recorder);

    /// The services it was made from.
    [[nodiscard]] const SuccessorGeneratorPtr<Kind>& successor_generator() const noexcept { return m_successor_generator; }

    [[nodiscard]] const StateRepositoryPtr<Kind>& state_repository() const noexcept { return m_state_repository; }

    [[nodiscard]] const AxiomEvaluatorPtr<Kind>& axiom_evaluator() const noexcept { return m_axiom_evaluator; }

private:
    bool enumerate(const NodeBuilderView<Kind>& node,
                   const std::function<bool(SuccessorBuilder<DeterministicTag, Kind>&)>& visit,
                   const SuccessorOptions<Kind>& options);

    SuccessorGeneratorPtr<Kind> m_successor_generator;
    StateRepositoryPtr<Kind> m_state_repository;
    AxiomEvaluatorPtr<Kind> m_axiom_evaluator;
};

}

#endif
