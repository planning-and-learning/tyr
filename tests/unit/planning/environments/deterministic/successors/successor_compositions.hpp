// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_COMPOSITIONS_HPP_
#define TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_COMPOSITIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/node_concepts.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_builder.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <concepts>
#include <initializer_list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <urd/elements/builder.hpp>
#include <urd/elements/child_view.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vector>

// The successors the tests take, composed from a generator and
// tyr/planning/environments/successors/successors.hpp: single successors, successors enumerated (labeled by
// their interned bindings, or not), as lists, packed, and interned bindings; registered in a state repository, or
// unregistered (closed under the axioms in builders of its pool).

namespace tyr::tests
{
/// The built state a node holds (urd::built_view): what a test reads of a node it built (a generator's successor, a
/// repository's node).
template<TaskKind Kind, typename C, typename R>
planning::StateBuilderView<Kind> built_state(const urd::borrowed_view<planning::Node<Kind>, C, R>& node)
{ return urd::built_view(node.state()); }

/// The built state of a node a holder holds built (a labeled node's, a plan's: urd::built_view).
template<TaskKind Kind, typename... Vs>
planning::StateBuilderView<Kind> built_state(const urd::child_view<planning::Node<Kind>, Vs...>& node)
{ return built_state(urd::built_view(node)); }

/// A node of a builder interned into `repository` (urd's generic insert: its state first, then its record): its key.
template<TaskKind Kind>
urd::index<planning::Node<Kind>> interned_node(planning::StateRepository<Kind>& repository, const std::type_identity_t<planning::NodeBuilderView<Kind>>& node)
{ return repository.insert(node, repository.builders()).first.index(); }

/// The transition applying `binding` (interned, or borrowed from a generator), stored in `repository`: a labeled node's
/// label.
template<TaskKind Kind, typename Binding>
urd::index<planning::TransitionVariant> transition_of(planning::StateRepository<Kind>& repository, Binding binding)
{
    // Built as a label (a borrowed binding's row copied), stored with its records.
    auto transition = urd::builder<planning::TransitionVariant, planning::StateRepository<Kind>> {};
    planning::build_action_transition(transition, repository.builders(), binding);
    return repository.insert(transition, repository.builders()).first.index();
}

/// A labeled node's record from its label and its node, the node interned into `repository`.
template<TaskKind Kind>
urd::data<planning::LabeledNode<Kind>> labeled_record(planning::StateRepository<Kind>& repository,
                                                      urd::index<planning::TransitionVariant> label,
                                                      const std::type_identity_t<planning::NodeBuilderView<Kind>>& node)
{ return urd::data<planning::LabeledNode<Kind>>(label, interned_node<Kind>(repository, node)); }

/// A labeled node's record from the action binding its label applies and its node, both stored in `repository`.
template<TaskKind Kind>
urd::data<planning::LabeledNode<Kind>>
labeled_record(planning::StateRepository<Kind>& repository, formalism::ActionRowView binding, const std::type_identity_t<planning::NodeBuilderView<Kind>>& node)
{ return labeled_record<Kind>(repository, transition_of(repository, binding), node); }

/// A labeled node of a builder, packed (its label interned) and kept apart from it, its node interned into `repository`.
template<TaskKind Kind>
urd::data<planning::LabeledNode<Kind>> labeled_record(planning::StateRepository<Kind>& repository,
                                                      const std::type_identity_t<planning::LabeledNodeBuilderView<Kind>>& labeled)
{ return labeled_record<Kind>(repository, urd::interned_view(labeled.label()).index(), urd::built_view(labeled.node())); }

/// A deterministic successor to write into: its state `state` (a builder of the pool of `repository`, its state
/// repository), the rest empty.
template<TaskKind Kind>
planning::SuccessorBuilder<tyr::DeterministicTag, Kind> successor_into(const planning::StateRepository<Kind>& repository,
                                                                            planning::StateBuilderHandle<Kind> state)
{
    auto successor = planning::SuccessorBuilder<tyr::DeterministicTag, Kind> {};
    successor.state = std::move(state);
    successor.state_repository = &repository;
    return successor;
}

/// The deterministic environment over the three services, shared (a search or a solver takes it).
template<TaskKind Kind>
std::shared_ptr<planning::Environment<tyr::DeterministicTag, Kind>> deterministic_environment(const planning::SuccessorGeneratorPtr<Kind>& generator,
                                                                                                   const planning::StateRepositoryPtr<Kind>& repository,
                                                                                                   const planning::AxiomEvaluatorPtr<Kind>& axiom_evaluator)
{ return std::make_shared<planning::Environment<tyr::DeterministicTag, Kind>>(generator, repository, axiom_evaluator); }

/// The action binding a labeled node's label (a stored transition) applies or starts, through its task's repository.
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

/// Whether two labels (stored transitions, possibly of different state repositories) are the same transition: of one
/// kind, its action binding (a key of the task's repository, which both share) and open action alike.
template<typename Lhs, typename Rhs>
bool same_label(const Lhs& lhs, const Rhs& rhs)
{
    const auto left = urd::interned_view(lhs).variant();
    const auto right = urd::interned_view(rhs).variant();
    return left.index() == right.index() && std::visit(
               [&]<typename L>(const L& view)
               {
                   using T = typename urd::view_kind<L>::type;
                   const auto& other = std::get<L>(right);
                   if constexpr (std::same_as<T, planning::ActionTransition>)
                       return view.binding().index() == other.binding().index();
                   else if constexpr (std::same_as<T, planning::EndTransition>)
                       return view.binding().index() == other.binding().index() && view.open() == other.open();
                   else
                       return true;
               },
               left);
}

/// Successors closed under the axioms in builders of `repository`'s pool, not registered.
template<TaskKind Kind>
struct Unregistered
{
    planning::StateRepository<Kind>* repository;
};

/// The repository successors are written through: registering ones, or unregistered ones'.
template<TaskKind Kind>
planning::StateRepository<Kind>& repository_of(planning::StateRepository<Kind>& storage)
{ return storage; }

template<TaskKind Kind>
planning::StateRepository<Kind>& repository_of(const Unregistered<Kind>& storage)
{ return *storage.repository; }

template<TaskKind Kind>
using OwnedNodeBuilderViewList = std::vector<planning::OwnedNodeBuilderView<Kind>>;
template<TaskKind Kind>
using OwnedLabeledNodeBuilderViewList = std::vector<planning::OwnedLabeledNodeBuilderView<Kind>>;
template<TaskKind Kind>
using OwnedNodeRecordViewList = std::vector<planning::OwnedNodeRecordView<Kind>>;
template<TaskKind Kind>
using OwnedLabeledNodeRecordViewList = std::vector<planning::OwnedLabeledNodeRecordView<Kind>>;

template<TaskKind Kind, typename Storage>
void validate_storage(planning::SuccessorGenerator<Kind>& generator, Storage& storage, planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    const auto& repository = repository_of<Kind>(storage);
    if (repository.task() != generator.task() || axiom_evaluator.task() != generator.task())
        throw std::invalid_argument("tests: the successor generator, state repository and axiom evaluator must be of one task.");
}

/// The three steps for `state`, a builder of `repository`: the lookup, the axiom step unless a state of its identity is
/// registered already, registering; with `parent` and `delta`, stored as its changes to `parent`.
template<TaskKind Kind>
void register_state(planning::StateRepository<Kind>& repository,
                    planning::AxiomEvaluator<Kind>& axiom_evaluator,
                    urd::builder<planning::State<Kind>, planning::StateRepository<Kind>>& state)
{
    if (!repository.find(state, repository.builders()).has_value())
    {
        axiom_evaluator.extend(state, repository);
        repository.insert(state, repository.builders());
    }
}

template<TaskKind Kind>
void register_state(planning::StateRepository<Kind>& repository,
                    planning::AxiomEvaluator<Kind>& axiom_evaluator,
                    urd::builder<planning::State<Kind>, planning::StateRepository<Kind>>& state,
                    const std::type_identity_t<planning::StateBuilderView<Kind>>& parent,
                    const planning::StateDelta& delta)
{
    const auto hint = planning::SuccessorHint<Kind>::of(parent, delta, repository);
    if (hint.has_value())
    {
        if (!repository.find(state, repository.builders(), *hint).has_value())
        {
            axiom_evaluator.extend(state, repository);
            repository.insert(state, repository.builders(), *hint);
        }
    }
    else if (!repository.find(state, repository.builders()).has_value())
    {
        axiom_evaluator.extend(state, repository);
        repository.insert(state, repository.builders());
    }
}

/// The successor of `node` by `binding`, as a node builder: registered in a repository, or closed under the axioms and not
/// registered.
/// The applicable actions of `binding`'s schema in `node`'s state, evaluated for it alone.
template<TaskKind Kind, typename Binding>
planning::ApplicableActions<Kind>
actions_for(planning::SuccessorGenerator<Kind>& generator, const std::type_identity_t<planning::NodeBuilderView<Kind>>& node, Binding binding)
{ return generator.applicable_actions(node, planning::ActionBindingFilter<Kind> { .action = planning::action_of(binding), .accept = {}, .stop = {} }); }

/// Calls `callback` with each applicable binding of `node` `filter` lets through, borrowed (the actions evaluated for the
/// enumeration).
template<TaskKind Kind, typename Callback>
bool for_each_borrowed_binding(planning::SuccessorGenerator<Kind>& generator,
                               const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                               const planning::ActionBindingFilter<Kind>& filter,
                               const Callback& callback)
{
    const auto actions = generator.applicable_actions(node, filter);
    return generator.for_each_applicable_action_binding(actions, callback);
}

/// The ground condition of `binding` (an interned action binding of `task`): a ground action's own, a lifted action's
/// grounded in the task's repository.
template<TaskKind Kind>
formalism::ConjunctiveConditionView<GroundTag> ground_condition(const planning::TaskPtr<Kind>& task, formalism::ActionRowView binding)
{
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        for (const auto action : task->task().ground_actions())
            if (formalism::row_of(action).index() == binding.index())
                return formalism::condition_of(action);
        throw std::invalid_argument("ground_condition: the binding is no ground action of the task.");
    }
    else
    {
        auto builder = formalism::Builder {};
        auto objects = urd::flat_vector<urd::index<formalism::Object>> {};
        for (const auto object : binding.template get<urd::index<formalism::Object>>())
            objects.push_back(object);
        auto grounder = formalism::GroundingContext { builder, *task->repository(), objects };
        return formalism::ground(formalism::condition_of(binding.relation()), grounder, *task->fdr_context()).first;
    }
}

/// check_action_binding of `binding` alone (actions_for).
template<TaskKind Kind, typename Binding>
planning::ActionBindingStatus
check_action_binding(planning::SuccessorGenerator<Kind>& generator, const std::type_identity_t<planning::NodeBuilderView<Kind>>& node, Binding binding)
{ return generator.check_action_binding(actions_for(generator, node, binding), binding); }

template<TaskKind Kind, typename Binding>
planning::NodeBuilder<Kind> successor_builder(planning::SuccessorGenerator<Kind>& generator,
                                              const planning::ApplicableActions<Kind>& actions,
                                              Binding binding,
                                              planning::StateRepository<Kind>& repository,
                                              planning::AxiomEvaluator<Kind>& axiom_evaluator,
                                              planning::StateDelta& delta)
{
    auto successor = planning::SuccessorBuilder<tyr::DeterministicTag, Kind> {};
    successor.state = repository.state_builder();
    successor.state_repository = &repository;
    successor.parent = actions.node().state().unpack();
    if (!generator.generate_successor(actions, binding, successor))
        throw std::invalid_argument("successor: the transition cannot happen.");
    // Its state registered (as its changes to its parent), its label not: a node, which keeps no label.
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
    std::swap(delta, successor.delta);
    return result;
}

template<TaskKind Kind, typename Binding>
planning::NodeBuilder<Kind> successor_builder(planning::SuccessorGenerator<Kind>& generator,
                                              const planning::ApplicableActions<Kind>& actions,
                                              Binding binding,
                                              const Unregistered<Kind>& storage,
                                              planning::AxiomEvaluator<Kind>& axiom_evaluator,
                                              planning::StateDelta& delta)
{
    auto successor = planning::SuccessorBuilder<tyr::DeterministicTag, Kind> {};
    successor.state = storage.repository->state_builder();
    successor.state_repository = storage.repository;
    successor.parent = actions.node().state().unpack();
    if (!generator.generate_successor(actions, binding, successor))
        throw std::invalid_argument("successor: the transition cannot happen.");
    axiom_evaluator.extend(successor);
    auto labeled = successor.labeled_node();
    auto result = urd::take(urd::built(labeled.node));
    std::swap(delta, successor.delta);
    return result;
}

template<TaskKind Kind, typename Binding, typename Storage>
planning::OwnedNodeBuilderView<Kind> get_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                        const planning::ApplicableActions<Kind>& actions,
                                                        Binding binding,
                                                        Storage& storage,
                                                        planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    validate_storage(generator, storage, axiom_evaluator);
    auto delta = planning::StateDelta {};
    return planning::OwnedNodeBuilderView<Kind>(successor_builder(generator, actions, binding, storage, axiom_evaluator, delta), &repository_of<Kind>(storage));
}

/// get_successor_node of `binding` alone (actions_for).
template<TaskKind Kind, typename Binding, typename Storage>
planning::OwnedNodeBuilderView<Kind> get_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                        const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                        Binding binding,
                                                        Storage& storage,
                                                        planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    return get_successor_node(generator, actions_for(generator, node, binding), binding, storage, axiom_evaluator);
}

/// Like get_successor_node, labeled by `binding`, interned.
template<TaskKind Kind, typename Binding, typename Storage>
planning::OwnedLabeledNodeBuilderView<Kind> get_labeled_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                                       const planning::ApplicableActions<Kind>& actions,
                                                                       Binding binding,
                                                                       Storage& storage,
                                                                       planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    validate_storage(generator, storage, axiom_evaluator);
    auto delta = planning::StateDelta {};
    auto labeled = planning::LabeledNodeBuilder<Kind> {};
    labeled.label = transition_of(repository_of<Kind>(storage), binding);
    urd::builder_of(labeled.node, repository_of<Kind>(storage).builders()) = successor_builder(generator, actions, binding, storage, axiom_evaluator, delta);
    return planning::OwnedLabeledNodeBuilderView<Kind>(std::move(labeled), &repository_of<Kind>(storage));
}

/// get_labeled_successor_node of `binding` alone (actions_for).
template<TaskKind Kind, typename Binding, typename Storage>
planning::OwnedLabeledNodeBuilderView<Kind> get_labeled_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                                       const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                                       Binding binding,
                                                                       Storage& storage,
                                                                       planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    return get_labeled_successor_node(generator, actions_for(generator, node, binding), binding, storage, axiom_evaluator);
}

template<TaskKind Kind, typename Binding>
planning::OwnedNodeRecordView<Kind> get_packed_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                              const planning::ApplicableActions<Kind>& actions,
                                                              Binding binding,
                                                              planning::StateRepository<Kind>& repository,
                                                              planning::AxiomEvaluator<Kind>& axiom_evaluator)
{ return planning::OwnedNodeRecordView<Kind>(get_successor_node(generator, actions, binding, repository, axiom_evaluator).pack(), &repository); }

template<TaskKind Kind, typename Binding>
planning::OwnedNodeRecordView<Kind> get_packed_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                              const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                              Binding binding,
                                                              planning::StateRepository<Kind>& repository,
                                                              planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    return get_packed_successor_node(generator, actions_for(generator, node, binding), binding, repository, axiom_evaluator);
}

/// Calls `callback` with the successor (an OwnedNodeBuilderView) of each applicable binding `filter` reports.
template<TaskKind Kind, typename Storage, typename Callback>
bool for_each_successor_node(planning::SuccessorGenerator<Kind>& generator,
                             const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                             const planning::ActionBindingFilter<Kind>& filter,
                             Storage& storage,
                             planning::AxiomEvaluator<Kind>& axiom_evaluator,
                             const Callback& callback)
{
    validate_storage(generator, storage, axiom_evaluator);
    auto delta = planning::StateDelta {};
    const auto actions = generator.applicable_actions(node, filter);
    return generator.for_each_applicable_action_binding(
        actions,
        [&](planning::ActionBindingView<Kind> binding)
        {
            return callback(planning::OwnedNodeBuilderView<Kind>(successor_builder(generator, actions, binding, storage, axiom_evaluator, delta),
                                                                 &repository_of<Kind>(storage)));
        });
}

/// Like for_each_successor_node, each successor labeled by its binding, interned (an OwnedLabeledNodeBuilderView).
template<TaskKind Kind, typename Storage, typename Callback>
bool for_each_labeled_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                     const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                     const planning::ActionBindingFilter<Kind>& filter,
                                     Storage& storage,
                                     planning::AxiomEvaluator<Kind>& axiom_evaluator,
                                     const Callback& callback)
{
    validate_storage(generator, storage, axiom_evaluator);
    auto delta = planning::StateDelta {};
    const auto actions = generator.applicable_actions(node, filter);
    return generator.for_each_applicable_action_binding(actions,
                                                        [&](planning::ActionBindingView<Kind> borrowed)
                                                        {
                                                            auto labeled = planning::LabeledNodeBuilder<Kind> {};
                                                            labeled.label = transition_of(repository_of<Kind>(storage), borrowed);
                                                            urd::builder_of(labeled.node, repository_of<Kind>(storage).builders()) =
                                                                successor_builder(generator, actions, borrowed, storage, axiom_evaluator, delta);
                                                            return callback(
                                                                planning::OwnedLabeledNodeBuilderView<Kind>(std::move(labeled), &repository_of<Kind>(storage)));
                                                        });
}

template<TaskKind Kind, typename Storage>
void get_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                         const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                         const planning::ActionBindingFilter<Kind>& filter,
                         Storage& storage,
                         planning::AxiomEvaluator<Kind>& axiom_evaluator,
                         OwnedNodeBuilderViewList<Kind>& out_nodes)
{
    out_nodes.clear();
    for_each_successor_node(generator,
                            node,
                            filter,
                            storage,
                            axiom_evaluator,
                            [&](planning::OwnedNodeBuilderView<Kind> successor)
                            {
                                out_nodes.push_back(std::move(successor));
                                return true;
                            });
}

template<TaskKind Kind, typename Storage>
OwnedNodeBuilderViewList<Kind> get_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                                                   const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                   const planning::ActionBindingFilter<Kind>& filter,
                                                   Storage& storage,
                                                   planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto result = OwnedNodeBuilderViewList<Kind> {};
    get_successor_nodes(generator, node, filter, storage, axiom_evaluator, result);
    return result;
}

template<TaskKind Kind, typename Storage>
void get_labeled_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                                 const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                 const planning::ActionBindingFilter<Kind>& filter,
                                 Storage& storage,
                                 planning::AxiomEvaluator<Kind>& axiom_evaluator,
                                 OwnedLabeledNodeBuilderViewList<Kind>& out_nodes)
{
    out_nodes.clear();
    for_each_labeled_successor_node(generator,
                                    node,
                                    filter,
                                    storage,
                                    axiom_evaluator,
                                    [&](planning::OwnedLabeledNodeBuilderView<Kind> successor)
                                    {
                                        out_nodes.push_back(std::move(successor));
                                        return true;
                                    });
}

template<TaskKind Kind, typename Storage>
OwnedLabeledNodeBuilderViewList<Kind> get_labeled_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                                                                  const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                                  const planning::ActionBindingFilter<Kind>& filter,
                                                                  Storage& storage,
                                                                  planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto result = OwnedLabeledNodeBuilderViewList<Kind> {};
    get_labeled_successor_nodes(generator, node, filter, storage, axiom_evaluator, result);
    return result;
}

template<TaskKind Kind>
OwnedNodeRecordViewList<Kind> get_packed_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                                                         const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                         const planning::ActionBindingFilter<Kind>& filter,
                                                         planning::StateRepository<Kind>& repository,
                                                         planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto result = OwnedNodeRecordViewList<Kind> {};
    for_each_successor_node(generator,
                            node,
                            filter,
                            repository,
                            axiom_evaluator,
                            [&](const planning::OwnedNodeBuilderView<Kind>& successor)
                            {
                                result.emplace_back(successor.pack(), &repository);
                                return true;
                            });
    return result;
}

template<TaskKind Kind>
OwnedLabeledNodeRecordViewList<Kind> get_packed_labeled_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                                                                        const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                                        const planning::ActionBindingFilter<Kind>& filter,
                                                                        planning::StateRepository<Kind>& repository,
                                                                        planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto result = OwnedLabeledNodeRecordViewList<Kind> {};
    for_each_labeled_successor_node(generator,
                                    node,
                                    filter,
                                    repository,
                                    axiom_evaluator,
                                    [&](const planning::OwnedLabeledNodeBuilderView<Kind>& successor)
                                    {
                                        result.emplace_back(labeled_record<Kind>(repository, successor), &repository);
                                        return true;
                                    });
    return result;
}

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

/// The applicable bindings `filter` reports, interned.
using ActionBindings = urd::Store<urd::sequence<formalism::ActionRowView>>;

template<TaskKind Kind, typename Callback>
bool for_each_applicable_action_binding(planning::SuccessorGenerator<Kind>& generator,
                                        const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                        const planning::ActionBindingFilter<Kind>& filter,
                                        const Callback& callback)
{
    const auto actions = generator.applicable_actions(node, filter);
    return generator.for_each_applicable_action_binding(actions,
                                                        [&](planning::ActionBindingView<Kind> binding)
                                                        { return callback(interned_binding(generator, binding)); });
}

template<TaskKind Kind>
void get_applicable_action_bindings(planning::SuccessorGenerator<Kind>& generator,
                                    const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                    const planning::ActionBindingFilter<Kind>& filter,
                                    ActionBindings& out_bindings)
{
    out_bindings.clear();
    for_each_applicable_action_binding(generator,
                                       node,
                                       filter,
                                       [&](formalism::ActionRowView binding)
                                       {
                                           out_bindings.push_back(binding);
                                           return true;
                                       });
}

template<TaskKind Kind>
ActionBindings get_applicable_action_bindings(planning::SuccessorGenerator<Kind>& generator,
                                              const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                              const planning::ActionBindingFilter<Kind>& filter)
{
    auto result = ActionBindings {};
    get_applicable_action_bindings(generator, node, filter, result);
    return result;
}

/// A binding's status (check_action_binding) and, where it is APPLICABLE, the binding interned in the task's repository.
struct ActionBindingResult
{
    planning::ActionBindingStatus status = planning::ActionBindingStatus::INAPPLICABLE;
    std::optional<formalism::ActionRowView> binding;
};

/// The status of `binding` (check_action_binding), and the binding interned where it is applicable.
template<TaskKind Kind, typename Binding>
ActionBindingResult
try_get_applicable_action_binding(planning::SuccessorGenerator<Kind>& generator, const planning::ApplicableActions<Kind>& actions, Binding binding)
{
    const auto status = generator.check_action_binding(actions, binding);
    if (status != planning::ActionBindingStatus::APPLICABLE)
        return { status, std::nullopt };
    if constexpr (std::same_as<Binding, formalism::ActionRowView>)
    {
        return { status, binding };
    }
    else if constexpr (std::same_as<Kind, GroundTag>)
    {
        // An applicable ground binding names a ground action of the task: its row is interned already.
        auto row = urd::make<ygg::Row<formalism::ActionVariant<LiftedTag>>>(planning::action_of(binding), binding.values());
        return { status, generator.task()->repository()->find(row) };
    }
    else
    {
        return { status, interned_binding<Kind>(generator, binding) };
    }
}

/// try_get_applicable_action_binding of `binding` alone (actions_for).
template<TaskKind Kind, typename Binding>
ActionBindingResult try_get_applicable_action_binding(planning::SuccessorGenerator<Kind>& generator,
                                                                const std::type_identity_t<planning::NodeBuilderView<Kind>>& node,
                                                                Binding binding)
{ return try_get_applicable_action_binding(generator, actions_for(generator, node, binding), binding); }

/// A node of `repository` owned on its own: the initial node, a registered state's node, a packed node unpacked.
template<TaskKind Kind>
planning::OwnedNodeBuilderView<Kind> owned_initial_node(planning::StateRepository<Kind>& repository, planning::AxiomEvaluator<Kind>& axiom_evaluator)
{ return repository.initial_node(axiom_evaluator); }

template<TaskKind Kind, typename Key>
planning::OwnedNodeBuilderView<Kind> owned_node(const planning::StateRepository<Kind>& repository, const Key& key)
{ return planning::OwnedNodeBuilderView<Kind>(urd::clone(urd::record(urd::resolve(key, repository).unpack())), &repository); }

/// The initial node of `repository`, packed, with metric `metric` (a search's start node).
template<TaskKind Kind>
planning::OwnedNodeRecordView<Kind>
packed_initial_node(planning::StateRepository<Kind>& repository, planning::AxiomEvaluator<Kind>& axiom_evaluator, ygg::float_t metric)
{
    const auto initial = owned_initial_node(repository, axiom_evaluator);
    return planning::OwnedNodeRecordView<Kind>(urd::data<planning::Node<Kind>>(tyr::tests::built_state(initial).pack().index(), metric), &repository);
}

/// A node of `state` (any view of it: registered or not) with metric `metric`: the state copied into a builder of its
/// repository's pool, its index as it is.
template<TaskKind Kind>
planning::OwnedNodeBuilderView<Kind> node_of_state(const std::type_identity_t<planning::StateBuilderView<Kind>>& state, ygg::float_t metric)
{
    auto builder = state.context().state_builder();
    builder->assign(state);
    return planning::OwnedNodeBuilderView<Kind>(
        planning::NodeBuilder<Kind> { .index = {}, .state = std::move(builder), .metric = metric, .total_cost = metric, .total_time = 0 },
        &state.context());
}

/// A packed node unpacked: its state unpacked from its repository, and its metric.
template<TaskKind Kind>
planning::OwnedNodeBuilderView<Kind> unpacked(const planning::OwnedNodeRecordView<Kind>& node)
{ return planning::OwnedNodeBuilderView<Kind>(urd::clone(urd::record(node.unpack())), &node.context()); }

template<TaskKind Kind>
planning::OwnedLabeledNodeBuilderView<Kind> unpacked(const planning::OwnedLabeledNodeRecordView<Kind>& node)
{
    auto labeled = planning::LabeledNodeBuilder<Kind> {};
    labeled.label = node.label().index();
    urd::builder_of(labeled.node, node.context().builders()) = urd::clone(urd::record(node.node().unpack()));
    return planning::OwnedLabeledNodeBuilderView<Kind>(std::move(labeled), &node.context());
}

/// A node of a builder, packed and kept apart from it (a start or goal node a search takes or reports).
template<TaskKind Kind>
planning::OwnedNodeRecordView<Kind> packed(const std::type_identity_t<planning::NodeBuilderView<Kind>>& node)
{ return planning::OwnedNodeRecordView<Kind>(node.pack(), &node.context()); }

/// A node a holder holds built (a labeled node's, a plan's), packed likewise.
template<TaskKind Kind, typename... Vs>
planning::OwnedNodeRecordView<Kind> packed(const urd::child_view<planning::Node<Kind>, Vs...>& node)
{ return packed<Kind>(urd::built_view(node)); }

/// The plan from `start` through the labeled nodes `steps` (records, their nodes stored in `start`'s repository), unpacked
/// from that repository: each a builder of its pool.
template<TaskKind Kind>
planning::OwnedPlanBuilderView<tyr::DeterministicTag, Kind> make_plan(const std::type_identity_t<planning::NodeBuilderView<Kind>>& start,
                                                                           std::initializer_list<urd::data<planning::LabeledNode<Kind>>> steps)
{
    const auto& repository = start.context();
    auto plan = planning::PlanBuilder<tyr::DeterministicTag, Kind>();
    urd::builder_of(plan.start_node, repository.builders()) = urd::clone(urd::record(start.unpack()));
    for (const auto& step : steps)
    {
        auto& labeled = urd::builder_of(plan.labeled_succ_nodes.emplace_back(), repository.builders());
        labeled.label = step.label;
        urd::builder_of(labeled.node, repository.builders()) = urd::clone(urd::record(urd::resolve(step.node, repository).unpack()));
    }
    return planning::OwnedPlanBuilderView<tyr::DeterministicTag, Kind>(std::move(plan), &repository);
}

}

#endif
