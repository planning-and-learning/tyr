// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_COMPOSITIONS_HPP_
#define TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_COMPOSITIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/node_concepts.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_builder.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <concepts>
#include <initializer_list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <urd/elements/child.hpp>
#include <urd/elements/pack.hpp>
#include <urd/elements/view.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>

// The successors the tests take, composed from a generator and
// tyr/planning/environments/successors/successors.hpp: single successors, successors enumerated (labeled by
// their interned bindings, or not), as lists, packed, and interned bindings; registered in a state repository, or
// unregistered (in builders of its pool).

namespace tyr::tests
{
/// The state a node holds, as its builder (unpack(): the builder it holds built, or the registered state's where it is
/// kept by its key): what a test reads of a node (a generator's successor, a repository's node, a plan's).
template<urd::RecordView V>
auto built_state(const V& node)
{ return node.state().unpack(); }

/// The state of a node a holder holds built (a successor's, a plan's: urd::built_view), likewise.
template<TaskKind Kind, typename... Vs>
planning::SharedUnextendedStateBuilderView<Kind> built_state(const urd::child_view<planning::UnextendedNode<Kind>, Vs...>& node)
{ return built_state(urd::built_view(node)); }

/// A state extended by the axioms of its task: what a test hands a heuristic or a goal strategy.
template<TaskKind Kind>
planning::OwnedExtendedStateBuilderView<Kind> extended_state(const planning::SharedUnextendedStateBuilderView<Kind>& state)
{ return planning::AxiomEvaluator<Kind>::create(state.context().task())->extend(state); }

/// The state a node holds, extended.
template<typename V>
    requires requires(const V& node) { node.state(); }
auto extended_state(const V& node)
{ return extended_state(built_state(node)); }

/// The applicable actions `filter` lets through in a node, and that node extended, which they read.
template<TaskKind Kind>
struct EvaluatedActions
{
    planning::OwnedExtendedNodeBuilderView<Kind> node;
    planning::ApplicableActions<Kind> actions;

    EvaluatedActions(planning::SuccessorGenerator<Kind>& generator,
                     const planning::UnextendedNodeBuilderView<Kind>& unextended,
                     planning::AxiomEvaluator<Kind>& axiom_evaluator,
                     planning::ActionBindingFilter<Kind> filter = {}) :
        node(axiom_evaluator.extend(unextended)),
        actions(generator.applicable_actions(node, std::move(filter)))
    {
    }

    EvaluatedActions(planning::SuccessorGenerator<Kind>& generator,
                     const planning::UnextendedNodeBuilderView<Kind>& node,
                     planning::ActionBindingFilter<Kind> filter = {}) :
        EvaluatedActions(generator, node, *planning::AxiomEvaluator<Kind>::create(generator.task()), std::move(filter))
    {
    }

    EvaluatedActions(const EvaluatedActions&) = delete;
    EvaluatedActions& operator=(const EvaluatedActions&) = delete;
};

/// The transition applying `binding` (interned, or borrowed from a generator): a successor's label, a builder of
/// `repository`'s pool (a borrowed binding's row copied).
template<TaskKind Kind, typename Binding>
urd::built_child<planning::TransitionVariant, planning::StateRepository<Kind>> transition_of(planning::StateRepository<Kind>& repository, Binding binding)
{
    auto transition = repository.builders().template checkout<planning::TransitionVariant>();
    planning::build_action_transition(*transition, repository.builders(), binding);
    return transition;
}

/// A successor of `repository` labeled by the transition applying `binding`, its node a copy of `node`'s builder.
template<TaskKind Kind>
planning::OwnedSuccessorBuilderView<tyr::DeterministicTag, Kind> labeled_successor(planning::StateRepository<Kind>& repository,
                                                                                   formalism::ActionRowView binding,
                                                                                   const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node)
{
    auto labeled = planning::SuccessorBuilder<tyr::DeterministicTag, Kind> {};
    labeled.label = transition_of(repository, binding);
    urd::builder_of(labeled.node, repository.builders()) = urd::clone(urd::record(node));
    return urd::resolve(std::move(labeled), repository);
}

/// A successor kept apart from the one it copies (a builder of `repository`'s pool, its label and node copied).
template<TaskKind Kind>
planning::OwnedSuccessorBuilderView<tyr::DeterministicTag, Kind>
labeled_successor(planning::StateRepository<Kind>& repository, const std::type_identity_t<planning::SuccessorBuilderView<tyr::DeterministicTag, Kind>>& labeled)
{ return urd::resolve(urd::clone(urd::record(labeled), repository.builders()), repository); }

/// A deterministic successor to write into: its state `state` (a builder of the pool of `repository`, its state
/// repository), the rest empty.
template<TaskKind Kind>
planning::SuccessorBuilder<tyr::DeterministicTag, Kind> successor_into(const planning::StateRepository<Kind>& repository,
                                                                       planning::UnextendedStateBuilderHandle<Kind> state)
{
    auto successor = planning::SuccessorBuilder<tyr::DeterministicTag, Kind> {};
    urd::builder_of(successor.node, repository.builders()).state = std::move(state);
    return successor;
}

/// The state of a deterministic successor, taken out of its node.
template<TaskKind Kind>
planning::UnextendedStateBuilderHandle<Kind> take_state(planning::SuccessorBuilder<tyr::DeterministicTag, Kind>& successor)
{ return std::move(std::get<planning::UnextendedStateBuilderHandle<Kind>>(urd::built(successor.node).state)); }

/// The deterministic environment over the three services, shared (a search or a solver takes it).
template<TaskKind Kind>
std::shared_ptr<planning::Environment<tyr::DeterministicTag, Kind>> deterministic_environment(const planning::SuccessorGeneratorPtr<Kind>& generator,
                                                                                              const planning::StateRepositoryPtr<Kind>& repository,
                                                                                              const planning::AxiomEvaluatorPtr<Kind>& axiom_evaluator)
{ return std::make_shared<planning::Environment<tyr::DeterministicTag, Kind>>(generator, repository, axiom_evaluator); }

/// A transition's action binding as an interned row of the task's repository `repository`: an interned one as it is, a
/// row of the label's own (a lifted binding copied) interned there.
template<typename Binding>
formalism::ActionRowView binding_row(const Binding& binding, formalism::Repository& repository)
{
    return urd::visit_view(binding,
                           [&]<typename V>(const V& row) -> formalism::ActionRowView
                           {
                               if constexpr (urd::Indexed<V>)
                                   return row;
                               else
                               {
                                   auto builder = formalism::Builder {};
                                   return repository.insert(row, builder).first;
                               }
                           });
}

/// The action binding a label (a successor's, or a transition built on its own) applies or starts: an interned row of its
/// task's repository (binding_row).
template<typename Label>
formalism::ActionRowView label_binding(const Label& label)
{
    const auto variant = label.variant();
    const auto* action = std::get_if<0>(&variant);
    if (action == nullptr)
        throw std::invalid_argument("label_binding: only an action's transition has an action binding of its own.");
    return binding_row(action->binding(), *label.context().task()->repository());
}

/// Whether two labels (of possibly different state repositories) are the same transition: of one kind, its action
/// binding (as a row of the task's repository, which both share: binding_row) and open action alike.
template<typename Lhs, typename Rhs>
bool same_label(const Lhs& lhs, const Rhs& rhs)
{
    const auto left = lhs.variant();
    const auto right = rhs.variant();
    auto& repository = *lhs.context().task()->repository();
    return left.index() == right.index()
           && std::visit(
               [&]<typename L>(const L& view)
               {
                   using T = urd::view_kind_t<L>;
                   const auto& other = std::get<L>(right);
                   if constexpr (std::same_as<T, planning::ActionTransition>)
                       return binding_row(view.binding(), repository).index() == binding_row(other.binding(), repository).index();
                   else if constexpr (std::same_as<T, planning::EndTransition>)
                       return binding_row(view.binding(), repository).index() == binding_row(other.binding(), repository).index()
                              && view.open() == other.open();
                   else
                       return true;
               },
               left);
}

/// Successors in builders of `repository`'s pool, not registered.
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
using OwnedUnextendedNodeBuilderViewList = urd::Sequence<planning::OwnedUnextendedNodeBuilderView<Kind>>;
template<TaskKind Kind>
using OwnedSuccessorBuilderViewList = urd::Sequence<planning::OwnedSuccessorBuilderView<tyr::DeterministicTag, Kind>>;

template<TaskKind Kind, typename Storage>
void validate_storage(planning::SuccessorGenerator<Kind>& generator, Storage& storage, planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    const auto& repository = repository_of<Kind>(storage);
    if (repository.task() != generator.task() || axiom_evaluator.task() != generator.task())
        throw std::invalid_argument("tests: the successor generator, state repository and axiom evaluator must be of one task.");
}

/// The steps for `state`, a builder of `repository`: the lookup and, unless a state of its identity is registered already,
/// registering (as its changes to its parent where it has one).
template<TaskKind Kind>
void register_state(planning::StateRepository<Kind>& repository, planning::UnextendedStateBuilder<Kind>& state)
{
    if (!repository.find(state).has_value())
        repository.insert(state);
}

/// The successor of `node` by `binding`, as a node builder: registered in a repository, or not registered.
/// The applicable actions of `binding`'s schema in `node`'s state, evaluated for it alone.
template<TaskKind Kind, typename Binding>
EvaluatedActions<Kind>
actions_for(planning::SuccessorGenerator<Kind>& generator, const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node, Binding binding)
{ return { generator, node, planning::ActionBindingFilter<Kind> { .action = formalism::action_of(binding), .accept = {}, .stop = {} } }; }

/// Calls `callback` with each binding of `actions` that has a successor: the generator reports those whose effects are
/// invalid too.
template<TaskKind Kind, typename Callback>
bool for_each_valid_binding(planning::SuccessorGenerator<Kind>& generator, const planning::ApplicableActions<Kind>& actions, const Callback& callback)
{
    return generator.for_each_applicable_action_binding(
        actions,
        [&](planning::ActionBindingView<Kind> binding)
        { return generator.check_action_binding(actions, binding) != planning::ActionBindingStatus::APPLICABLE || callback(binding); });
}

/// Calls `callback` with each applicable binding of `node` `filter` lets through, borrowed (the actions evaluated for the
/// enumeration).
template<TaskKind Kind, typename Callback>
bool for_each_borrowed_binding(planning::SuccessorGenerator<Kind>& generator,
                               const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                               const planning::ActionBindingFilter<Kind>& filter,
                               const Callback& callback)
{
    const auto evaluated = EvaluatedActions<Kind>(generator, node, filter);
    const auto& actions = evaluated.actions;
    return for_each_valid_binding(generator, actions, callback);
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
        auto objects = urd::Sequence<urd::index<formalism::Object>, urd::flat> {};
        for (const auto object : binding.template get<urd::index<formalism::Object>>())
            objects.push_back(object);
        auto grounder = formalism::GroundingContext { builder, *task->repository(), objects };
        return formalism::ground(formalism::condition_of(binding.relation()), grounder, *task->fdr_context()).first;
    }
}

/// check_action_binding of `binding` alone (actions_for).
template<TaskKind Kind, typename Binding>
planning::ActionBindingStatus check_action_binding(planning::SuccessorGenerator<Kind>& generator,
                                                   const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                                   Binding binding)
{ return generator.check_action_binding(actions_for(generator, node, binding).actions, binding); }

template<TaskKind Kind, typename Binding>
planning::UnextendedNodeBuilder<Kind> successor_builder(planning::SuccessorGenerator<Kind>& generator,
                                                        const planning::ApplicableActions<Kind>& actions,
                                                        Binding binding,
                                                        planning::StateRepository<Kind>& repository)
{
    auto state = repository.state_builder();
    state->parent = actions.node().state().unextended();
    auto successor = successor_into<Kind>(repository, std::move(state));
    if (!generator.generate_successor(actions, binding, repository, successor))
        throw std::invalid_argument("successor: the transition cannot happen.");
    // Its state registered (as its changes to its parent), its label not: a node, which keeps no label.
    repository.find(successor);
    if (auto& registered = planning::state_of(successor); registered.index.is_none())
        repository.insert(registered);
    return std::exchange(urd::built(successor.node), {});
}

template<TaskKind Kind, typename Binding>
planning::UnextendedNodeBuilder<Kind> successor_builder(planning::SuccessorGenerator<Kind>& generator,
                                                        const planning::ApplicableActions<Kind>& actions,
                                                        Binding binding,
                                                        const Unregistered<Kind>& storage)
{
    auto successor = successor_into<Kind>(*storage.repository, storage.repository->state_builder());
    if (!generator.generate_successor(actions, binding, *storage.repository, successor))
        throw std::invalid_argument("successor: the transition cannot happen.");
    return std::exchange(urd::built(successor.node), {});
}

template<TaskKind Kind, typename Binding, typename Storage>
planning::OwnedUnextendedNodeBuilderView<Kind> get_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                                  const planning::ApplicableActions<Kind>& actions,
                                                                  Binding binding,
                                                                  Storage& storage,
                                                                  planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    validate_storage(generator, storage, axiom_evaluator);
    return urd::resolve(successor_builder(generator, actions, binding, storage), repository_of<Kind>(storage));
}

/// get_successor_node of `binding` alone (actions_for).
template<TaskKind Kind, typename Binding, typename Storage>
planning::OwnedUnextendedNodeBuilderView<Kind> get_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                                  const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                                                  Binding binding,
                                                                  Storage& storage,
                                                                  planning::AxiomEvaluator<Kind>& axiom_evaluator)
{ return get_successor_node(generator, actions_for(generator, node, binding).actions, binding, storage, axiom_evaluator); }

/// Like get_successor_node, labeled by `binding`, interned.
template<TaskKind Kind, typename Binding, typename Storage>
planning::OwnedSuccessorBuilderView<tyr::DeterministicTag, Kind> get_labeled_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                                                            const planning::ApplicableActions<Kind>& actions,
                                                                                            Binding binding,
                                                                                            Storage& storage,
                                                                                            planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    validate_storage(generator, storage, axiom_evaluator);
    auto labeled = planning::SuccessorBuilder<tyr::DeterministicTag, Kind> {};
    labeled.label = transition_of(repository_of<Kind>(storage), binding);
    urd::builder_of(labeled.node, repository_of<Kind>(storage).builders()) = successor_builder(generator, actions, binding, storage);
    return urd::resolve(std::move(labeled), repository_of<Kind>(storage));
}

/// get_labeled_successor_node of `binding` alone (actions_for).
template<TaskKind Kind, typename Binding, typename Storage>
planning::OwnedSuccessorBuilderView<tyr::DeterministicTag, Kind>
get_labeled_successor_node(planning::SuccessorGenerator<Kind>& generator,
                           const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                           Binding binding,
                           Storage& storage,
                           planning::AxiomEvaluator<Kind>& axiom_evaluator)
{ return get_labeled_successor_node(generator, actions_for(generator, node, binding).actions, binding, storage, axiom_evaluator); }

template<TaskKind Kind, typename Binding>
planning::OwnedUnextendedNodeBuilderView<Kind> get_packed_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                                         const planning::ApplicableActions<Kind>& actions,
                                                                         Binding binding,
                                                                         planning::StateRepository<Kind>& repository,
                                                                         planning::AxiomEvaluator<Kind>& axiom_evaluator)
{ return urd::resolve(planning::keyed_node<Kind>(get_successor_node(generator, actions, binding, repository, axiom_evaluator)), repository); }

template<TaskKind Kind, typename Binding>
planning::OwnedUnextendedNodeBuilderView<Kind> get_packed_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                                                         const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                                                         Binding binding,
                                                                         planning::StateRepository<Kind>& repository,
                                                                         planning::AxiomEvaluator<Kind>& axiom_evaluator)
{ return get_packed_successor_node(generator, actions_for(generator, node, binding).actions, binding, repository, axiom_evaluator); }

/// Calls `callback` with the successor (an OwnedUnextendedNodeBuilderView) of each applicable binding `filter` reports.
template<TaskKind Kind, typename Storage, typename Callback>
bool for_each_successor_node(planning::SuccessorGenerator<Kind>& generator,
                             const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                             const planning::ActionBindingFilter<Kind>& filter,
                             Storage& storage,
                             planning::AxiomEvaluator<Kind>& axiom_evaluator,
                             const Callback& callback)
{
    validate_storage(generator, storage, axiom_evaluator);
    const auto evaluated = EvaluatedActions<Kind>(generator, node, axiom_evaluator, filter);
    const auto& actions = evaluated.actions;
    return for_each_valid_binding(generator,
                                  actions,
                                  [&](planning::ActionBindingView<Kind> binding)
                                  { return callback(urd::resolve(successor_builder(generator, actions, binding, storage), repository_of<Kind>(storage))); });
}

/// Like for_each_successor_node, each successor labeled by its binding, interned (an OwnedLabeledNodeBuilderView).
template<TaskKind Kind, typename Storage, typename Callback>
bool for_each_labeled_successor_node(planning::SuccessorGenerator<Kind>& generator,
                                     const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                     const planning::ActionBindingFilter<Kind>& filter,
                                     Storage& storage,
                                     planning::AxiomEvaluator<Kind>& axiom_evaluator,
                                     const Callback& callback)
{
    validate_storage(generator, storage, axiom_evaluator);
    const auto evaluated = EvaluatedActions<Kind>(generator, node, axiom_evaluator, filter);
    const auto& actions = evaluated.actions;
    return for_each_valid_binding(generator,
                                  actions,
                                  [&](planning::ActionBindingView<Kind> borrowed)
                                  {
                                      auto labeled = planning::SuccessorBuilder<tyr::DeterministicTag, Kind> {};
                                      labeled.label = transition_of(repository_of<Kind>(storage), borrowed);
                                      urd::builder_of(labeled.node, repository_of<Kind>(storage).builders()) =
                                          successor_builder(generator, actions, borrowed, storage);
                                      return callback(urd::resolve(std::move(labeled), repository_of<Kind>(storage)));
                                  });
}

template<TaskKind Kind, typename Storage>
void get_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                         const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                         const planning::ActionBindingFilter<Kind>& filter,
                         Storage& storage,
                         planning::AxiomEvaluator<Kind>& axiom_evaluator,
                         OwnedUnextendedNodeBuilderViewList<Kind>& out_nodes)
{
    out_nodes.clear();
    for_each_successor_node(generator,
                            node,
                            filter,
                            storage,
                            axiom_evaluator,
                            [&](planning::OwnedUnextendedNodeBuilderView<Kind> successor)
                            {
                                out_nodes.push_back(std::move(successor));
                                return true;
                            });
}

template<TaskKind Kind, typename Storage>
OwnedUnextendedNodeBuilderViewList<Kind> get_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                                                             const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                                             const planning::ActionBindingFilter<Kind>& filter,
                                                             Storage& storage,
                                                             planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto result = OwnedUnextendedNodeBuilderViewList<Kind> {};
    get_successor_nodes(generator, node, filter, storage, axiom_evaluator, result);
    return result;
}

template<TaskKind Kind, typename Storage>
void get_labeled_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                                 const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                 const planning::ActionBindingFilter<Kind>& filter,
                                 Storage& storage,
                                 planning::AxiomEvaluator<Kind>& axiom_evaluator,
                                 OwnedSuccessorBuilderViewList<Kind>& out_nodes)
{
    out_nodes.clear();
    for_each_labeled_successor_node(generator,
                                    node,
                                    filter,
                                    storage,
                                    axiom_evaluator,
                                    [&](planning::OwnedSuccessorBuilderView<tyr::DeterministicTag, Kind> successor)
                                    {
                                        out_nodes.push_back(std::move(successor));
                                        return true;
                                    });
}

template<TaskKind Kind, typename Storage>
OwnedSuccessorBuilderViewList<Kind> get_labeled_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                                                                const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                                                const planning::ActionBindingFilter<Kind>& filter,
                                                                Storage& storage,
                                                                planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto result = OwnedSuccessorBuilderViewList<Kind> {};
    get_labeled_successor_nodes(generator, node, filter, storage, axiom_evaluator, result);
    return result;
}

template<TaskKind Kind>
OwnedUnextendedNodeBuilderViewList<Kind> get_kept_successor_nodes(planning::SuccessorGenerator<Kind>& generator,
                                                                  const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                                                  const planning::ActionBindingFilter<Kind>& filter,
                                                                  planning::StateRepository<Kind>& repository,
                                                                  planning::AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto result = OwnedUnextendedNodeBuilderViewList<Kind> {};
    for_each_successor_node(generator,
                            node,
                            filter,
                            repository,
                            axiom_evaluator,
                            [&](const planning::OwnedUnextendedNodeBuilderView<Kind>& successor)
                            {
                                result.emplace_back(planning::keyed_node<Kind>(successor), &repository);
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
using ActionBindings = urd::Sequence<formalism::ActionRowView>;

template<TaskKind Kind, typename Callback>
bool for_each_applicable_action_binding(planning::SuccessorGenerator<Kind>& generator,
                                        const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                        const planning::ActionBindingFilter<Kind>& filter,
                                        const Callback& callback)
{
    const auto evaluated = EvaluatedActions<Kind>(generator, node, filter);
    const auto& actions = evaluated.actions;
    return for_each_valid_binding(generator,
                                  actions,
                                  [&](planning::ActionBindingView<Kind> binding) { return callback(interned_binding(generator, binding)); });
}

template<TaskKind Kind>
void get_applicable_action_bindings(planning::SuccessorGenerator<Kind>& generator,
                                    const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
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
                                              const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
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
        auto row = urd::data<ygg::Row<formalism::ActionVariant<LiftedTag>>>();
        row.relation = formalism::action_of(binding).index();
        urd::assign(row.values, binding.values());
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
                                                      const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node,
                                                      Binding binding)
{ return try_get_applicable_action_binding(generator, actions_for(generator, node, binding).actions, binding); }

/// A node of `repository` owned on its own: the initial node, or a copy of a node (one kept by its state's key).
template<TaskKind Kind>
planning::OwnedUnextendedNodeBuilderView<Kind> owned_initial_node(planning::StateRepository<Kind>& repository)
{ return repository.initial_node(); }

/// The initial node of `repository`, kept by its state's key, with metric `metric` (a search's start node).
template<TaskKind Kind>
planning::OwnedUnextendedNodeBuilderView<Kind> packed_initial_node(planning::StateRepository<Kind>& repository, ygg::float_t metric)
{
    const auto initial = owned_initial_node(repository);
    // Its total-cost the metric (a task without one), so that its successors' metrics continue it.
    return urd::resolve(planning::keyed_node<Kind>(initial.state().index(), metric, planning::Accumulators { .total_cost = metric }), repository);
}

/// A node of `state` (any view of it: registered or not) with metric `metric`: the state copied into a builder of its
/// repository's pool, its index as it is.
template<TaskKind Kind>
planning::OwnedUnextendedNodeBuilderView<Kind> node_of_state(const std::type_identity_t<planning::UnextendedStateBuilderView<Kind>>& state, ygg::float_t metric)
{
    auto builder = state.context().state_builder();
    builder->assign(state);
    return urd::resolve(planning::UnextendedNodeBuilder<Kind> { .state = std::move(builder), .metric = metric, .total_cost = metric, .total_time = 0 },
                        state.context());
}

/// A node kept by its state's key, its state built: the registered state's builder from its repository, its metric and
/// accumulators as they are.
template<TaskKind Kind>
planning::OwnedUnextendedNodeBuilderView<Kind> unpacked(const planning::OwnedUnextendedNodeBuilderView<Kind>& node)
{ return urd::resolve(planning::built_node<Kind>(node), node.context()); }

/// A node of `repository` (one kept by its state's key) owned on its own, its state built from the repository (unpacked).
template<TaskKind Kind>
planning::OwnedUnextendedNodeBuilderView<Kind> owned_node(const planning::StateRepository<Kind>& repository, const planning::UnextendedNodeBuilder<Kind>& node)
{ return unpacked<Kind>(planning::OwnedUnextendedNodeBuilderView<Kind>(node, &repository)); }

/// A node of a builder kept apart from it by its state's key (keyed_node: a start or goal node a search takes or reports).
template<TaskKind Kind>
planning::OwnedUnextendedNodeBuilderView<Kind> packed(const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& node)
{ return urd::resolve(planning::keyed_node<Kind>(node), node.context()); }

/// A node a holder holds built (a successor's, a plan's), kept likewise.
template<TaskKind Kind, typename... Vs>
planning::OwnedUnextendedNodeBuilderView<Kind> packed(const urd::child_view<planning::UnextendedNode<Kind>, Vs...>& node)
{ return packed<Kind>(urd::built_view(node)); }

/// The plan from `start` through the successors `steps` (labeled_successor), each copied into a builder of `start`'s
/// repository's pool.
template<TaskKind Kind>
planning::OwnedPlanBuilderView<tyr::DeterministicTag, Kind>
make_plan(const std::type_identity_t<planning::UnextendedNodeBuilderView<Kind>>& start,
          std::initializer_list<planning::OwnedSuccessorBuilderView<tyr::DeterministicTag, Kind>> steps)
{
    const auto& repository = start.context();
    auto plan = planning::PlanBuilder<tyr::DeterministicTag, Kind>();
    urd::builder_of(plan.start_node, repository.builders()) = urd::clone(urd::record(start.unpack()));
    for (const auto& step : steps)
        urd::builder_of(plan.successors.emplace_back(), repository.builders()) = urd::clone(urd::record(step), repository.builders());
    return urd::resolve(std::move(plan), repository);
}

}

#endif
