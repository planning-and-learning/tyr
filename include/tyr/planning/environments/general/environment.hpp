// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_GENERAL_ENVIRONMENT_HPP_
#define TYR_PLANNING_ENVIRONMENTS_GENERAL_ENVIRONMENT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/environments/general/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/extended_node_view.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <concepts>
#include <functional>
#include <optional>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>

namespace tyr::planning
{

/// A successor in the general environment, of the kind its shape is: deterministic (one distribution of one outcome),
/// nondeterministic (several distributions of one outcome each: an adversary picks), probabilistic (one distribution of
/// several outcomes: chance picks), or general (an adversary picks a distribution, chance an outcome of it).
template<TaskKind Kind>
using GeneralSuccessor = std::variant<SuccessorBuilder<DeterministicTag, Kind>,
                                      SuccessorBuilder<NondeterministicTag, Kind>,
                                      SuccessorBuilder<ProbabilisticTag, Kind>,
                                      SuccessorBuilder<GeneralTag, Kind>>;

/// A successor of the general environment's enumeration: the builder of its kind the enumeration reuses.
template<TaskKind Kind>
using GeneralSuccessorRef = std::variant<SuccessorBuilder<DeterministicTag, Kind>*,
                                         SuccessorBuilder<NondeterministicTag, Kind>*,
                                         SuccessorBuilder<ProbabilisticTag, Kind>*,
                                         SuccessorBuilder<GeneralTag, Kind>*>;

/// The successors of a node in the general environment, each in the list of its kind, in the order they are found.
template<TaskKind Kind>
struct GeneralSuccessors
{
    urd::Sequence<OwnedSuccessorBuilderView<DeterministicTag, Kind>> deterministic;
    urd::Sequence<OwnedSuccessorBuilderView<NondeterministicTag, Kind>> nondeterministic;
    urd::Sequence<OwnedSuccessorBuilderView<ProbabilisticTag, Kind>> probabilistic;
    urd::Sequence<OwnedSuccessorBuilderView<GeneralTag, Kind>> general;
};

/// A callback over the general environment's successors: a SuccessorVisitor of each kind.
template<typename V, typename Kind>
concept GeneralSuccessorVisitor =
    SuccessorVisitor<V, SuccessorBuilder<DeterministicTag, Kind>> && SuccessorVisitor<V, SuccessorBuilder<NondeterministicTag, Kind>>
    && SuccessorVisitor<V, SuccessorBuilder<ProbabilisticTag, Kind>> && SuccessorVisitor<V, SuccessorBuilder<GeneralTag, Kind>>;

/// The general environment: an adversary picks a distribution over outcomes, chance an outcome of it (oneof and
/// probabilistic effects, in any nesting). Each successor is of the kind its shape is (GeneralSuccessor). It generates;
/// the steps on a successor are its services' (StateRepository::find and insert, AxiomEvaluator::extend,
/// SuccessorGenerator::applicable).
template<TaskKind Kind>
class Environment<GeneralTag, Kind>
{
public:
    /// Over the three services, each kept alive. Throws std::invalid_argument, naming the environment and the feature,
    /// unless the environment gives the task its exact successors (supports), or where the services are not of one task.
    Environment(SuccessorGeneratorPtr<Kind> successor_generator, StateRepositoryPtr<Kind> state_repository, AxiomEvaluatorPtr<Kind> axiom_evaluator);

    /// Over services of its own, made for `task`.
    explicit Environment(const TaskPtr<Kind>& task);

    /// Every step at once: the successors of `node` (of the repository) that can happen, kept, each in the list of its
    /// kind. With `insert` (the default) the states are registered; without, they
    /// stay builders. Each label is the successor's own.
    GeneralSuccessors<Kind> successors(const UnextendedNodeBuilderView<Kind>& node, bool insert = true)
    { return successors(m_axiom_evaluator->extend(node), insert); }

    /// As above, of a node extended already (AxiomEvaluator::extend).
    GeneralSuccessors<Kind> successors(const ExtendedNodeBuilderView<Kind>& node, bool insert = true);

    /// Calls `visit` with each successor of `node` that `filter` lets through, as the builder of its kind: its applicable
    /// action bindings, then, in a temporal task, the end of each open action and the next timed initial literals, where
    /// they can happen. Nothing is registered or interned. Each kind's successor is one reused
    /// across the transitions, which `visit` may take (std::exchange, or StateRepository::insert). A `visit` that returns
    /// nothing continues; one that returns false stops. Whether every transition was visited. Not reentrant for the same
    /// generator.
    template<GeneralSuccessorVisitor<Kind> Visit>
    bool for_each_successor(const UnextendedNodeBuilderView<Kind>& node, const Visit& visit, const ActionBindingFilter<Kind>& filter = {})
    { return for_each_successor(m_axiom_evaluator->extend(node), visit, filter); }

    /// As above, of a node extended already (AxiomEvaluator::extend).
    template<GeneralSuccessorVisitor<Kind> Visit>
    bool for_each_successor(const ExtendedNodeBuilderView<Kind>& node, const Visit& visit, const ActionBindingFilter<Kind>& filter = {})
    {
        const auto dispatch = [&visit](GeneralSuccessorRef<Kind> successor)
        {
            return std::visit(
                [&visit]<typename S>(S* built) -> bool
                {
                    if constexpr (std::same_as<std::invoke_result_t<const Visit&, S&>, void>)
                    {
                        std::invoke(visit, *built);
                        return true;
                    }
                    else
                    {
                        return std::invoke(visit, *built);
                    }
                },
                successor);
        };
        return enumerate(node, std::cref(dispatch), filter);
    }

    /// The successor of `node` by one known transition, without enumerating the node (a plan replayed, a chosen action
    /// applied), of the kind its shape is: `transition` a label (TransitionLabel), or a successor's label as its view
    /// reads it. None where the transition cannot happen. Nothing is registered. The initial
    /// transition from the initial node gives the task's initial distribution (deterministic where the initial state is
    /// certain); from any other node it is std::invalid_argument.
    template<typename Transition>
    std::optional<GeneralSuccessor<Kind>> successor(const UnextendedNodeBuilderView<Kind>& node, const Transition& transition);

    /// The services it was made from.
    [[nodiscard]] const SuccessorGeneratorPtr<Kind>& successor_generator() const noexcept { return m_successor_generator; }

    [[nodiscard]] const StateRepositoryPtr<Kind>& state_repository() const noexcept { return m_state_repository; }

    [[nodiscard]] const AxiomEvaluatorPtr<Kind>& axiom_evaluator() const noexcept { return m_axiom_evaluator; }

private:
    bool
    enumerate(const ExtendedNodeBuilderView<Kind>& node, const std::function<bool(GeneralSuccessorRef<Kind>)>& visit, const ActionBindingFilter<Kind>& filter);

    SuccessorGeneratorPtr<Kind> m_successor_generator;
    StateRepositoryPtr<Kind> m_state_repository;
    AxiomEvaluatorPtr<Kind> m_axiom_evaluator;
};

}

#endif
