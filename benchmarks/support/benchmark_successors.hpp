// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successor_concepts.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_builder.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <concepts>
#include <optional>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

// The successors the benchmarks time, composed from a generator and
// tyr/planning/environments/successors/successors.hpp as a caller does.
namespace tyr::benchmarks
{

/// A binding the generator handed out, interned into its task's repository (a ground one is its ground action's row,
/// interned already).
template<TaskKind Kind>
formalism::ActionRowView interned_binding(planning::SuccessorGenerator<Kind>& generator, planning::ActionBindingView<Kind> binding)
{
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        return binding;
    }
    else
    {
        auto builder = formalism::Builder {};
        return generator.task()->repository()->insert(binding, builder).first;
    }
}

/// Labels `successor` by the transition applying the interned `binding` (its key held, as a caller's label is built).
template<TaskKind Kind, typename Successor>
void label_by(Successor& successor, planning::StateRepository<Kind>& repository, formalism::ActionRowView binding)
{ planning::build_action_transition(urd::builder_of(successor.label, repository.builders()), repository.builders(), binding); }

/// The registered successor by `binding` of the node of `actions` (its applicable actions; its state stored as its
/// changes to the node's); none where the transition cannot happen (a durative start that could never end, or whose
/// open actions' over-all conditions fail once applied: the environment keeps only the others).
template<TaskKind Kind, typename Binding>
std::optional<planning::UnextendedNodeBuilder<Kind>> registered_successor(planning::SuccessorGenerator<Kind>& generator,
                                                                          const planning::ApplicableActions<Kind>& actions,
                                                                          Binding binding,
                                                                          planning::StateRepository<Kind>& repository,
                                                                          planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    const auto& node = actions.node();
    // Its state a builder of the repository, its parent the node's state.
    auto successor = planning::SuccessorBuilder<tyr::DeterministicTag, Kind> {};
    auto state = repository.state_builder();
    state->parent = node.state().unextended();
    urd::builder_of(successor.node, repository.builders()).state = std::move(state);
    if (!generator.generate_successor(actions, binding, repository, successor))
        return std::nullopt;
    repository.find(successor);
    if (!generator.applicable(successor, repository, axiom_evaluator))
        return std::nullopt;
    if (auto& registered = planning::state_of(successor); registered.index.is_none())
        repository.insert(registered);
    return std::exchange(urd::built(successor.node), {});
}

/// The registered successors of the applicable bindings `filter` reports that can happen, each labeled by its
/// transition, stored.
template<TaskKind Kind>
void labeled_successors(planning::SuccessorGenerator<Kind>& generator,
                        const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                        const planning::ActionBindingFilter<Kind>& filter,
                        planning::StateRepository<Kind>& repository,
                        planning::AxiomEvaluator<Kind>& axiom_evaluator,
                        planning::SuccessorList<tyr::DeterministicTag, Kind>& out_successors)
{
    out_successors.clear();
    const auto extended = axiom_evaluator.extend(node);
    const auto actions = generator.applicable_actions(extended, filter);
    generator.for_each_applicable_action_binding(actions,
                                                 [&](planning::ActionBindingView<Kind> borrowed)
                                                 {
                                                     const auto binding = interned_binding<Kind>(generator, borrowed);
                                                     auto successor = registered_successor(generator, actions, binding, repository, axiom_evaluator);
                                                     if (!successor.has_value())
                                                         return true;
                                                     auto& labeled = out_successors.emplace_back();
                                                     label_by(labeled, repository, binding);
                                                     urd::builder_of(labeled.node, repository.builders()) = std::move(*successor);
                                                     return true;
                                                 });
}

/// The applicable bindings `filter` reports, interned.
template<TaskKind Kind>
void interned_bindings(planning::SuccessorGenerator<Kind>& generator,
                       const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                       const planning::ActionBindingFilter<Kind>& filter,
                       planning::AxiomEvaluator<Kind>& axiom_evaluator,
                       urd::Sequence<formalism::ActionRowView>& out_bindings)
{
    out_bindings.clear();
    const auto extended = axiom_evaluator.extend(node);
    const auto actions = generator.applicable_actions(extended, filter);
    generator.for_each_applicable_action_binding(actions,
                                                 [&](planning::ActionBindingView<Kind> binding)
                                                 {
                                                     out_bindings.push_back(interned_binding<Kind>(generator, binding));
                                                     return true;
                                                 });
}
}
