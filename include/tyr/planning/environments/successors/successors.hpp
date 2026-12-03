// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSORS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSORS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/general/successors/successor_builder.hpp"
#include "tyr/planning/environments/general/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successor_builder.hpp"
#include "tyr/planning/environments/successors/successor_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/state_view.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <functional>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <urd/elements/builder.hpp>
#include <urd/elements/content.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>

// What the environments share: the options of an enumeration (SuccessorOptions) and what nature picks from in a
// successor being built. The environments themselves are classes (tyr/planning/environments/deterministic/environment.hpp,
// tyr/planning/environments/successors/environment.hpp); the steps on a successor are its services'.

namespace tyr::planning
{

/// Whether environment E gives `task` its exact successors, as its branching decides: the deterministic one where a
/// transition has one outcome, the nondeterministic one where no outcome has a probability, the probabilistic one where
/// outcomes lie in one distribution, the general one always. Time, durations and trajectory constraints are carried by the
/// states, so every environment supports them.
template<EnvironmentTag E, TaskKind Kind>
bool supports(formalism::TaskView<Kind> task)
{
    if constexpr (std::same_as<E, DeterministicTag>)
        return !formalism::has_oneof(task) && !formalism::is_probabilistic(task);
    else if constexpr (std::same_as<E, NondeterministicTag>)
        return !formalism::is_probabilistic(task);
    else if constexpr (std::same_as<E, ProbabilisticTag>)
        return !formalism::has_oneof(task);
    else
        return true;
}

/// What an enumeration of a node's successors does beyond visiting each (for_each_successor), every member optional:
/// - `action`: only the bindings of this action (and then no end of an open action, no timed initial literals);
/// - `accept`: each candidate binding is inspected first, before its effects are checked and its successor generated; a
///   rejected one is not reported (pruning by label);
/// - `arrange`: called once every transition is known, with their labels (borrowed for the call) and `order` holding
///   their positions as enumerated; it rewrites `order` to the positions to generate, in the order to generate them (a
///   shuffle, one picked by a policy or at random, none). Without it nothing is buffered: each successor is generated as
///   its transition is found;
/// - `stop`: polled before the enumeration and before each candidate; true ends it.
template<TaskKind Kind>
struct SuccessorOptions : ActionBindingFilter<Kind>
{
    std::function<void(std::span<const TransitionLabel<Kind>> labels, std::vector<std::size_t>& order)> arrange;
};

/// A successor where nature acts as the environment wrote it from a node (SuccessorBuilder<E, Kind>): its record's
/// builder (its label and its outcomes, or in the general environment its distributions of them, their states builders of
/// the node's state repository, neither closed under the axioms nor registered) and that state repository, which the
/// environment sets and through which its states are read (the builder holds no context: rule S2); and whether its states
/// are closed under the axioms (AxiomEvaluator::extend).
template<EnvironmentTag E, TaskKind Kind>
struct SuccessorBuilder
{
    urd::builder<Successor<E, Kind>, StateRepository<Kind>> builder;
    const StateRepository<Kind>* state_repository = nullptr;
    bool closed = false;

    /// The state repository of its states (std::logic_error before the environment wrote it).
    [[nodiscard]] const StateRepository<Kind>& repository() const
    {
        if (state_repository == nullptr)
            throw std::logic_error("successors: the successor has no state repository: the environment writes it (for_each_successor, successor).");
        return *state_repository;
    }
};

/// Empties what nature picks from in a successor being built: its outcomes, or in the general environment its
/// distributions (they go back to their pool). A successor with none is not applicable.
template<NatureEnvironment E, TaskKind Kind>
void clear_outcomes(urd::builder<Successor<E, Kind>, StateRepository<Kind>>& out)
{
    if constexpr (std::same_as<E, GeneralTag>)
        out.distributions.clear();
    else
        out.outcomes.clear();
}

/// Whether a successor being built is applicable: nature has something to pick from.
template<NatureEnvironment E, TaskKind Kind>
bool has_outcomes(const urd::builder<Successor<E, Kind>, StateRepository<Kind>>& out)
{
    if constexpr (std::same_as<E, GeneralTag>)
        return !out.distributions.empty();
    else
        return !out.outcomes.empty();
}

/// Whether two outcomes (builders of one kind of outcome, their nodes and states built) are the same: equal metrics,
/// equal accumulators and equal states (read through `repository`: equal content, as the search compares states,
/// whatever their builders' representations).
template<TaskKind Kind, typename Outcome>
bool same_outcome(const StateRepository<Kind>& repository, const Outcome& lhs, const Outcome& rhs)
{
    const auto& lhs_node = urd::built(lhs.node);
    const auto& rhs_node = urd::built(rhs.node);
    return lhs_node.metric == rhs_node.metric && lhs_node.total_cost == rhs_node.total_cost && lhs_node.total_time == rhs_node.total_time
           && urd::equal_content(urd::resolve(urd::built(lhs_node.state), repository), urd::resolve(urd::built(rhs_node.state), repository));
}

/// Adds to `outcomes` (a successor's of environment E, or a distribution's) the outcome that `make(picks, outcome)`
/// fills, which returns whether it is valid (false: it fails); where chance draws it, with `probability`. An outcome
/// equal to an earlier one is merged into it (chance's probabilities add). Returns whether it is valid.
template<NatureEnvironment E, TaskKind Kind, typename Outcomes, typename Picks, typename Make>
bool add_outcome(const StateRepository<Kind>& repository, Outcomes& outcomes, ygg::float_t probability, Picks picks, Make& make)
{
    auto& outcome = urd::builder_of(outcomes.emplace_back(), repository.builders());
    const auto valid = make(picks, outcome);
    outcome.failed = !valid;
    if constexpr (ChanceEnvironment<E>)
        outcome.probability = probability;
    const auto earlier = std::span(outcomes).first(outcomes.size() - 1);
    const auto equal = std::ranges::find_if(earlier, [&](auto& existing) { return same_outcome(repository, urd::built(existing), outcome); });
    if (equal != earlier.end())
    {
        if constexpr (ChanceEnvironment<E>)
            urd::built(*equal).probability += probability;
        outcomes.pop_back();
    }
    return valid;
}

/// What applying a transition to a state builder gives: the successor's accumulators, and whether the happening fits the
/// state's temporal network (true where the task is not temporal).
struct Applied
{
    Accumulators accumulators;
    bool scheduled = true;
};

/// Starts the successor labeled by `label` in `out`, a builder of `repository`'s: `label(builder)` builds its transition
/// in place (a builder of the repository's pool where it holds none), nothing for nature to pick from yet (the transition
/// is not applicable unless something is added). What it held earlier goes back to its pool.
template<NatureEnvironment E, TaskKind Kind, typename Label>
void start_successor(urd::builder<Successor<E, Kind>, StateRepository<Kind>>& out, const StateRepository<Kind>& repository, const Label& label)
{
    label(urd::builder_of(out.label, repository.builders()));
    clear_outcomes(out);
}

/// Fills `outcome` (an outcome's builder, of any environment) with the node of `apply(builder) -> Applied`, written
/// into a state builder of `node`'s repository: its node a builder of the repository's pool (a built child), its state
/// that state builder (a built child), neither closed under the axioms nor registered (extend, applicable, insert; its
/// metric extend's, which reads the state closed), and its reward: the change of the task's (reward) to `node`'s state.
/// Returns whether the happening fits the state's temporal network (true where the task is not temporal).
template<TaskKind Kind, typename Outcome, typename Apply>
bool build_outcome(const NodeBuilderView<Kind>& node, Outcome& outcome, Apply apply)
{
    const auto& repository = node.context();
    auto state = repository.state_builder();
    const auto [accumulators, scheduled] = apply(*state);
    auto& built_node = urd::builder_of(outcome.node, repository.builders());
    outcome.reward = 0;
    if (const auto reward = repository.task()->reward(); reward.has_value())
    {
        const auto parent = node.state().unpack();
        outcome.reward = StateBuilderView<Kind>(state.get(), &repository).numeric_storage().get(*reward) - parent.numeric_storage().get(*reward);
    }
    built_node.state = std::move(state);
    built_node.metric = 0;
    built_node.total_cost = accumulators.total_cost;
    built_node.total_time = accumulators.total_time;
    return scheduled;
}

}

#endif
