// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_concepts.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_data.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <concepts>
#include <stdexcept>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>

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

/// The transition applying the interned `binding`, stored in `repository`: a labeled node's label.
template<TaskKind Kind>
urd::index<planning::TransitionVariant> transition_of(planning::StateRepository<Kind>& repository, formalism::ActionRowView binding)
{
    auto action = urd::data<planning::ActionTransition>(binding.index());
    auto transition = urd::data<planning::TransitionVariant>(planning::TransitionIndexVariant(repository.insert(action).first.index()));
    return repository.insert(transition).first.index();
}

/// The action binding a stored labeled node's label applies, through its task's repository.
template<typename Label>
formalism::ActionRowView label_binding(const Label& label)
{
    const auto transition = urd::interned_view(label);
    const auto variant = transition.variant();
    const auto* action = std::get_if<0>(&variant);
    if (action == nullptr)
        throw std::invalid_argument("label_binding: only an action's transition has an action binding of its own.");
    return urd::resolve(action->binding().index(), *transition.context().task()->repository());
}

/// The registered successor by `binding` of the node of `actions` (its applicable actions; its state stored as its
/// changes to the node's).
template<TaskKind Kind, typename Binding>
planning::NodeBuilder<Kind> registered_successor(planning::SuccessorGenerator<Kind>& generator,
                                                 const planning::ApplicableActions<Kind>& actions,
                                                 Binding binding,
                                                 planning::StateRepository<Kind>& repository,
                                                 planning::AxiomEvaluator<Kind>& axiom_evaluator,
                                                 planning::StateDelta& delta)
{
    const auto& node = actions.node();
    // The caller's delta lends its buffers to the successor for the steps.
    auto successor = planning::SuccessorBuilder<tyr::DeterministicTag, Kind> {};
    std::swap(successor.delta, delta);
    successor.state = repository.state_builder();
    successor.state_repository = &repository;
    successor.parent = node.state().unpack();
    if (!generator.generate_successor(actions, binding, successor))
        throw std::invalid_argument("successor: the transition cannot happen.");
    repository.find(successor);
    axiom_evaluator.extend(successor);
    if (successor.state->index.is_none())
    {
        const auto hint = planning::SuccessorHint<Kind>::of(*successor.parent, successor.delta, repository);
        if (hint.has_value())
            repository.insert(*successor.state, repository.builders(), *hint);
        else
            repository.insert(*successor.state, repository.builders());
    }
    auto labeled = successor.labeled_node();
    auto result = urd::take(urd::built(labeled.node));
    std::swap(successor.delta, delta);
    return result;
}

template<TaskKind Kind, typename Binding>
planning::NodeBuilder<Kind> registered_successor(planning::SuccessorGenerator<Kind>& generator,
                                                 const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                 Binding binding,
                                                 planning::StateRepository<Kind>& repository,
                                                 planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    // The applicable actions of `binding`'s schema, evaluated for it alone.
    const auto actions =
        generator.applicable_actions(node, planning::ActionBindingFilter<Kind> { .action = planning::action_of(binding), .accept = {}, .stop = {} });
    auto delta = planning::StateDelta {};
    return registered_successor(generator, actions, binding, repository, axiom_evaluator, delta);
}

/// The registered successors of the applicable bindings `filter` reports, each labeled by its transition, stored.
template<TaskKind Kind>
void labeled_successors(planning::SuccessorGenerator<Kind>& generator,
                        const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                        const planning::ActionBindingFilter<Kind>& filter,
                        planning::StateRepository<Kind>& repository,
                        planning::AxiomEvaluator<Kind>& axiom_evaluator,
                        planning::LabeledNodeList<Kind>& out_successors)
{
    out_successors.clear();
    auto delta = planning::StateDelta {};
    const auto actions = generator.applicable_actions(node, filter);
    generator.for_each_applicable_action_binding(actions,
                                                 [&](planning::ActionBindingView<Kind> borrowed)
                                                 {
                                                     const auto binding = interned_binding<Kind>(generator, borrowed);
                                                     auto& labeled = out_successors.emplace_back();
                                                     labeled.label = transition_of(repository, binding);
                                                     urd::builder_of(labeled.node, repository.builders()) =
                                                         registered_successor(generator, actions, binding, repository, axiom_evaluator, delta);
                                                     return true;
                                                 });
}

/// The applicable bindings `filter` reports, interned.
template<TaskKind Kind>
void interned_bindings(planning::SuccessorGenerator<Kind>& generator,
                       const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                       const planning::ActionBindingFilter<Kind>& filter,
                       urd::Store<urd::sequence<formalism::ActionRowView>>& out_bindings)
{
    out_bindings.clear();
    const auto actions = generator.applicable_actions(node, filter);
    generator.for_each_applicable_action_binding(actions,
                                                 [&](planning::ActionBindingView<Kind> binding)
                                                 {
                                                     out_bindings.push_back(interned_binding<Kind>(generator, binding));
                                                     return true;
                                                 });
}
}
