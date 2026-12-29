// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_ENVIRONMENT_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_ENVIRONMENT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/extended_node_view.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <concepts>
#include <functional>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// An environment that lists a transition's outcomes directly, one class for the two (nondeterministic: a transition's
/// outcomes, all listed, without probabilities; probabilistic: all its outcomes, each with its probability): a successor
/// is its label and its outcomes. It generates; the steps on a successor are its services'. The general environment:
/// tyr/planning/environments/general/environment.hpp.
template<OutcomeEnvironment E, TaskKind Kind>
class Environment<E, Kind>
{
public:
    /// Over the three services, each kept alive. Throws std::invalid_argument, naming the environment and the feature,
    /// unless the environment gives the task its exact successors (supports), or where the services are not of one task.
    Environment(SuccessorGeneratorPtr<Kind> successor_generator, StateRepositoryPtr<Kind> state_repository, AxiomEvaluatorPtr<Kind> axiom_evaluator);

    /// Over services of its own, made for `task`.
    explicit Environment(const TaskPtr<Kind>& task);

    /// Every step at once: the successors of `node` (of the repository) that can happen, kept.
    /// With `insert` (the default) the states are registered; without, they stay builders. Each label is the
    /// successor's own.
    urd::Sequence<OwnedSuccessorBuilderView<E, Kind>> successors(const UnextendedNodeBuilderView<Kind>& node, bool insert = true)
    { return successors(m_axiom_evaluator->extend(node), insert); }

    /// As above, of a node extended already (AxiomEvaluator::extend).
    urd::Sequence<OwnedSuccessorBuilderView<E, Kind>> successors(const ExtendedNodeBuilderView<Kind>& node, bool insert = true);

    /// Calls `visit` with each successor of `node` that `options` let through: its applicable action bindings, then, in a
    /// temporal task, the end of each open action and the next timed initial literals, where they can happen. Nothing is
    /// registered or interned. The successor is one reused across the transitions, which `visit`
    /// may take (urd::take, or StateRepository::insert). A `visit` that returns nothing continues; one that returns false
    /// stops. Whether every transition was visited. Not reentrant for the same generator.
    template<SuccessorVisitor<SuccessorBuilder<E, Kind>> Visit>
    bool for_each_successor(const UnextendedNodeBuilderView<Kind>& node, const Visit& visit, const SuccessorOptions<Kind>& options = {})
    { return for_each_successor(m_axiom_evaluator->extend(node), visit, options); }

    /// As above, of a node extended already (AxiomEvaluator::extend).
    template<SuccessorVisitor<SuccessorBuilder<E, Kind>> Visit>
    bool for_each_successor(const ExtendedNodeBuilderView<Kind>& node, const Visit& visit, const SuccessorOptions<Kind>& options = {})
    {
        if constexpr (std::same_as<std::invoke_result_t<const Visit&, SuccessorBuilder<E, Kind>&>, void>)
        {
            const auto continuing = [&visit](SuccessorBuilder<E, Kind>& successor)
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
    /// applied): `transition` a label (TransitionLabel), or a successor's label as its view reads it. A successor builder
    /// of the repository, with no outcome where the transition cannot happen. Nothing is
    /// registered. The initial transition from the initial node gives the task's initial distribution: an outcome per
    /// joint outcome of its probabilistic initial effects (PPDDL), each with its probability (they sum to 1; one outcome,
    /// the initial state, where the initial state is certain); from any other node it is std::invalid_argument.
    template<typename Transition>
    SuccessorBuilder<E, Kind> successor(const UnextendedNodeBuilderView<Kind>& node, const Transition& transition);

    /// The services it was made from.
    [[nodiscard]] const SuccessorGeneratorPtr<Kind>& successor_generator() const noexcept { return m_successor_generator; }

    [[nodiscard]] const StateRepositoryPtr<Kind>& state_repository() const noexcept { return m_state_repository; }

    [[nodiscard]] const AxiomEvaluatorPtr<Kind>& axiom_evaluator() const noexcept { return m_axiom_evaluator; }

private:
    bool
    enumerate(const ExtendedNodeBuilderView<Kind>& node, const std::function<bool(SuccessorBuilder<E, Kind>&)>& visit, const SuccessorOptions<Kind>& options);

    SuccessorGeneratorPtr<Kind> m_successor_generator;
    StateRepositoryPtr<Kind> m_state_repository;
    AxiomEvaluatorPtr<Kind> m_axiom_evaluator;
};

}

#endif
