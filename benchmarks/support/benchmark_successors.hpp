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
#include "tyr/planning/successors/transition_label.hpp"

#include <concepts>
#include <stdexcept>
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

/// The transition applying the interned `binding`, stored in `repository`: a labeled node's label.
template<TaskKind Kind>
urd::index<planning::Transition> transition_of(planning::StateRepository<Kind>& repository, formalism::ActionRowView binding)
{
    auto transition = urd::data<planning::Transition> {};
    transition.kind = planning::TransitionKind::APPLY;
    transition.binding = binding.index();
    return repository.insert(transition).first.index();
}

/// The action binding a stored labeled node's label applies.
template<typename Label>
auto label_binding(const Label& label)
{
    const auto binding = urd::interned_view(label).binding();
    if (!binding.has_value())
        throw std::invalid_argument("label_binding: an end and timed initial literals have no action binding.");
    return *binding;
}

/// The registered successor of `node` by `binding` (its state stored as its changes to the node's).
template<TaskKind Kind, typename Binding>
planning::NodeBuilder<Kind> registered_successor(planning::SuccessorGenerator<Kind>& generator,
                                                 const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                 Binding binding,
                                                 planning::StateRepository<Kind>& repository,
                                                 planning::AxiomEvaluator<Kind>& axiom_evaluator,
                                                 planning::StateDelta& delta)
{
    // The caller's delta lends its buffers to the successor for the steps.
    auto successor = planning::SuccessorBuilder<planning::DeterministicTag, Kind> {};
    std::swap(successor.delta, delta);
    successor.state = repository.state_builder();
    successor.state_repository = &repository;
    successor.parent = node.state().unpack();
    if (!generator.generate_successor(node, binding, successor))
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
    auto delta = planning::StateDelta {};
    return registered_successor(generator, node, binding, repository, axiom_evaluator, delta);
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
    generator.for_each_applicable_action_binding(node,
                                                 filter,
                                                 [&](planning::ActionBindingView<Kind> borrowed)
                                                 {
                                                     const auto binding = interned_binding<Kind>(generator, borrowed);
                                                     auto& labeled = out_successors.emplace_back();
                                                     urd::store(labeled.label, transition_of(repository, binding));
                                                     urd::builder_of(labeled.node, repository.builders()) =
                                                         registered_successor(generator, node, binding, repository, axiom_evaluator, delta);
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
    generator.for_each_applicable_action_binding(node,
                                                 filter,
                                                 [&](planning::ActionBindingView<Kind> binding)
                                                 {
                                                     out_bindings.push_back(interned_binding<Kind>(generator, binding));
                                                     return true;
                                                 });
}
}
