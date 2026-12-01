// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_ENVIRONMENT_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_ENVIRONMENT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/general/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/successors/transition_label.hpp"

#include <concepts>
#include <functional>
#include <type_traits>
#include <vector>

namespace tyr::planning
{

/// An environment in which nature acts, one class for the three (nondeterministic: a transition's outcomes, all listed,
/// without probabilities; probabilistic: all its outcomes, each with its probability; general: all its distributions
/// over outcomes, each with all its outcomes and their probabilities): a successor is its
/// label and its outcomes (in the general one its distributions of them). It generates; the steps on a successor are its
/// services'.
template<NatureEnvironment E, TaskKind Kind>
class Environment<E, Kind>
{
public:
    /// Over the three services, each kept alive. Throws std::invalid_argument, naming the environment and the feature,
    /// unless the environment gives the task its exact successors (supports), or where the services are not of one task.
    Environment(SuccessorGeneratorPtr<Kind> successor_generator,
                StateRepositoryPtr<Kind> state_repository,
                AxiomEvaluatorPtr<Kind> axiom_evaluator,
                MonitorProgramPtr<Kind> monitors);

    /// Every step at once: the successors of `node` (of the repository) that can happen, kept, their states closed under
    /// the axioms. With `insert` (the default) the states are registered and the labels interned; without, nothing is:
    /// the states stay builders and a borrowed label a transition of the successor's own.
    std::vector<OwnedSuccessorBuilderView<E, Kind>> successors(const NodeBuilderView<Kind>& node, bool insert = true);

    /// Calls `visit` with each successor of `node` that `options` let through: its applicable action bindings, then, in a
    /// temporal task, the end of each open action and the next timed initial literals, where they can happen. Nothing is
    /// closed under the axioms, registered or interned. The successor is one reused across the transitions, which `visit`
    /// may take (urd::take, or StateRepository::insert). A `visit` that returns nothing continues; one that returns false
    /// stops. Whether every transition was visited. Not reentrant for the same generator.
    template<SuccessorVisitor<SuccessorBuilder<E, Kind>> Visit>
    bool for_each_successor(const NodeBuilderView<Kind>& node, const Visit& visit, const SuccessorOptions<Kind>& options = {})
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
    /// applied): `transition` borrowed (TransitionLabel) or stored (TransitionView, or a labeled node's label that is). A successor builder of the
    /// repository, with no outcome where the transition cannot happen. Nothing is closed under the axioms or
    /// registered.
    template<typename Transition>
    SuccessorBuilder<E, Kind> successor(const NodeBuilderView<Kind>& node, const Transition& transition);

    /// The task's initial distribution: its successor of kind INITIAL, an outcome per joint outcome of its probabilistic
    /// initial effects (PPDDL), each with its probability (they sum to 1; one outcome, the initial state, where the
    /// initial state is certain), a builder of the repository: nothing is closed under the axioms or registered.
    SuccessorBuilder<E, Kind> initial_successor();

    /// The services it was made from.
    [[nodiscard]] const SuccessorGeneratorPtr<Kind>& successor_generator() const noexcept { return m_successor_generator; }

    [[nodiscard]] const StateRepositoryPtr<Kind>& state_repository() const noexcept { return m_state_repository; }

    [[nodiscard]] const AxiomEvaluatorPtr<Kind>& axiom_evaluator() const noexcept { return m_axiom_evaluator; }

    /// The monitor program its transitions step (formulas over the state trajectory, precondition preferences).
    [[nodiscard]] const MonitorProgramPtr<Kind>& monitors() const noexcept { return m_monitors; }

private:
    bool enumerate(const NodeBuilderView<Kind>& node, const std::function<bool(SuccessorBuilder<E, Kind>&)>& visit, const SuccessorOptions<Kind>& options);

    SuccessorGeneratorPtr<Kind> m_successor_generator;
    StateRepositoryPtr<Kind> m_state_repository;
    AxiomEvaluatorPtr<Kind> m_axiom_evaluator;
    MonitorProgramPtr<Kind> m_monitors;
};

}

#endif
