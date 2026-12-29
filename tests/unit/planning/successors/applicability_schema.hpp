// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_TESTS_UNIT_PLANNING_APPLICABILITY_SCHEMA_HPP_
#define TYR_TESTS_UNIT_PLANNING_APPLICABILITY_SCHEMA_HPP_

#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "planning/parser.hpp"
#include "planning/states/state_builders.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/nodes/node_concepts.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/programs/lifted/action.hpp"
#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/static_state.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/lifted/task_grounder_decl.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <gtest/gtest.h>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::tests
{

inline constexpr const char* kEffectValidityDomain = "effect-validity/domain.pddl";  // under task_fixture

inline constexpr const char* kEffectValidityProblem = "effect-validity/effect-validity-problem.pddl";  // under task_fixture

inline constexpr const char* kPairwiseConditionalEffectDomain = "pairwise-conditional-effect/domain.pddl";  // under task_fixture

inline constexpr const char* kPairwiseConditionalEffectProblem = "pairwise-conditional-effect/pairwise-conditional-effect-problem.pddl";  // under task_fixture

template<TaskKind Kind, bool Building = false>
void expect_schema_queries_match_filtered_successors()
{
    SCOPED_TRACE(Building ? "builder source" : "registered source");
    const auto make_lifted_task = []
    {
        return tyr::planning::Task<LiftedTag>::create(
            tyr::formalism::Parser(task_fixture(kEffectValidityDomain)).parse_task(task_fixture("effect-validity/schema-successors.pddl")));
    };
    const auto count_action_bindings = [](const auto& task)
    {
        auto count = size_t { 0 };
        for (const auto action : task->formalism_domain().actions())
            count += task->repository()->template size<ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>>(action.index());
        return count;
    };
    const auto task = [&]
    {
        if constexpr (std::same_as<Kind, GroundTag>)
            return make_lifted_task()->instantiate_ground_task().task;
        else
            return make_lifted_task();
    }();
    ASSERT_TRUE(task);
    auto axiom_evaluator = tyr::planning::AxiomEvaluator<Kind>::create(task);
    auto state_repository = tyr::planning::StateRepository<Kind>::create(task);
    auto source = tyr::planning::SuccessorGenerator<Kind>::create(task);
    auto worker = source->make_worker();
    auto registered_initial = tyr::tests::owned_initial_node(*state_repository);
    auto owned = state_repository->state_builder();
    owned->assign(tyr::tests::built_state(registered_initial));
    owned->set(urd::index<tyr::planning::UnextendedState<Kind>> {});
    ASSERT_TRUE(owned->index.is_none());
    const auto initial_node = [&]
    {
        if constexpr (Building)
            return tyr::tests::node_of_state<Kind>(urd::resolve(*owned, *state_repository), registered_initial.metric());
        else
            return tyr::tests::owned_node(
                *state_repository,
                tyr::planning::keyed_node<Kind>(tyr::tests::built_state(registered_initial).pack().index(), registered_initial.metric()));
    }();
    const auto actions = task->task().domain().actions();
    const auto offered_alias = std::ranges::find_if(actions, [](auto action) { return action.name().str() == "alias"; });
    const auto offered_valid = std::ranges::find_if(actions, [](auto action) { return action.name().str() == "valid"; });
    const auto offered_resize = std::ranges::find_if(actions, [](auto action) { return action.name().str() == "resize"; });
    const auto offered_dormant = std::ranges::find_if(actions, [](auto action) { return action.name().str() == "dormant"; });
    ASSERT_NE(offered_alias, actions.end());
    ASSERT_NE(offered_valid, actions.end());
    ASSERT_NE(offered_resize, actions.end());
    ASSERT_NE(offered_dormant, actions.end());
    const auto constants = task->task().domain().constants();
    const auto low = std::ranges::find_if(constants, [](auto object) { return object.name().str() == "low"; });
    const auto high = std::ranges::find_if(constants, [](auto object) { return object.name().str() == "high"; });
    ASSERT_NE(low, constants.end());
    ASSERT_NE(high, constants.end());
    const auto& object_repository = *task->repository();
    const auto distinct_indices = std::array { (*low).index(), (*high).index() };
    const auto aliased_indices = std::array { (*low).index(), (*low).index() };
    const auto invalid_indices = std::array { urd::index<formalism::Object> {}, (*low).index() };
    using ObjectIndices = std::span<const urd::index<formalism::Object>>;
    // An offered binding: the record a caller fills, kept for the rest of the test so that it is read through a
    // repository as a borrowed binding.
    auto offers = urd::Sequence<urd::builder<ygg::Row<tyr::formalism::ActionVariant<LiftedTag>>, tyr::formalism::Repository>, urd::stable_refs>();
    const auto offer = [&offers](auto action, ObjectIndices objects) -> const auto&
    {
        auto& data = offers.emplace_back();
        data.relation = action;
        for (const auto object : objects)
            data.values.push_back(object.value);
        return data;
    };
    const auto task_objects = task->task().objects();
    ASSERT_EQ(task_objects.size(), 1);
    const auto local_indices = std::array { task_objects[0].index(), (*low).index() };
    ASSERT_NE(&task_objects[0].context(), &(*low).context());
    // The same valid target indices are malformed in the smaller domain-only source repository (missing_source).
    const auto rejected_domain =
        std::same_as<Kind, GroundTag> ? tyr::planning::ActionBindingStatus::INAPPLICABLE : tyr::planning::ActionBindingStatus::OUTSIDE_PARAMETER_DOMAIN;
    const auto bindings_before_checks = count_action_bindings(task);
    for (auto* generator : { source.get(), worker.get() })
    {
        EXPECT_EQ(tyr::tests::check_action_binding(*generator, initial_node, object_repository.view(offer(*offered_valid, ObjectIndices {}))),
                  tyr::planning::ActionBindingStatus::APPLICABLE);
        EXPECT_EQ(tyr::tests::check_action_binding(*generator, initial_node, object_repository.view(offer(*offered_resize, ObjectIndices {}))),
                  tyr::planning::ActionBindingStatus::INAPPLICABLE);
        EXPECT_EQ(tyr::tests::check_action_binding(*generator, initial_node, object_repository.view(offer(*offered_alias, ObjectIndices(distinct_indices)))),
                  tyr::planning::ActionBindingStatus::APPLICABLE);
        EXPECT_EQ(tyr::tests::check_action_binding(*generator, initial_node, object_repository.view(offer(*offered_alias, ObjectIndices(aliased_indices)))),
                  tyr::planning::ActionBindingStatus::INAPPLICABLE);
        EXPECT_EQ(tyr::tests::check_action_binding(*generator, initial_node, object_repository.view(offer(*offered_alias, ObjectIndices(invalid_indices)))),
                  rejected_domain);
        EXPECT_EQ(tyr::tests::check_action_binding(*generator, initial_node, object_repository.view(offer(*offered_alias, ObjectIndices(local_indices)))),
                  rejected_domain);
        EXPECT_EQ(tyr::tests::check_action_binding(*generator, initial_node, (*low).context().view(offer(*offered_alias, ObjectIndices(local_indices)))),
                  rejected_domain);
        EXPECT_EQ(tyr::tests::check_action_binding(*generator,
                                                   initial_node,
                                                   object_repository.view(offer(*offered_dormant, ObjectIndices(distinct_indices).first(1)))),
                  rejected_domain);
        EXPECT_THROW(
            tyr::tests::check_action_binding(*generator, initial_node, object_repository.view(offer(*offered_alias, ObjectIndices(distinct_indices).first(1)))),
            std::invalid_argument);
    }
    EXPECT_EQ(count_action_bindings(task), bindings_before_checks);

    for (auto* generator : { source.get(), worker.get() })
    {
        const auto rejected = [&](auto action, ObjectIndices objects, const auto& repository, auto expected)
        {
            const auto before = count_action_bindings(task);
            const auto result = tyr::tests::try_get_applicable_action_binding(*generator, initial_node, repository.view(offer(action, objects)));
            EXPECT_EQ(result.status, expected);
            EXPECT_FALSE(result.binding);
            EXPECT_EQ(count_action_bindings(task), before);
        };
        rejected(*offered_resize, ObjectIndices {}, object_repository, tyr::planning::ActionBindingStatus::INAPPLICABLE);
        rejected(*offered_alias, ObjectIndices(aliased_indices), object_repository, tyr::planning::ActionBindingStatus::INAPPLICABLE);
        rejected(*offered_alias, ObjectIndices(invalid_indices), object_repository, rejected_domain);
        rejected(*offered_alias, ObjectIndices(local_indices), object_repository, rejected_domain);
        rejected(*offered_alias, ObjectIndices(local_indices), (*low).context(), rejected_domain);
        rejected(*offered_dormant, ObjectIndices(distinct_indices).first(1), object_repository, rejected_domain);
        const auto before_wrong_arity = count_action_bindings(task);
        EXPECT_THROW(tyr::tests::try_get_applicable_action_binding(*generator,
                                                                   initial_node,
                                                                   object_repository.view(offer(*offered_alias, ObjectIndices(distinct_indices).first(1)))),
                     std::invalid_argument);
        EXPECT_EQ(count_action_bindings(task), before_wrong_arity);

        for (const auto& [action, objects] : { std::pair(*offered_valid, ObjectIndices {}), std::pair(*offered_alias, ObjectIndices(distinct_indices)) })
        {
            const auto before = count_action_bindings(task);
            const auto result = tyr::tests::try_get_applicable_action_binding(*generator, initial_node, object_repository.view(offer(action, objects)));
            ASSERT_EQ(result.status, tyr::planning::ActionBindingStatus::APPLICABLE);
            ASSERT_TRUE(result.binding);
            EXPECT_EQ(result.binding.value().relation(), action);
            EXPECT_TRUE(std::ranges::equal(result.binding.value().template get<urd::index<formalism::Object>>(), objects));
            const auto published = count_action_bindings(task);
            EXPECT_EQ(published, before + (std::same_as<Kind, LiftedTag> && generator == source.get() ? 1 : 0));
            const auto repeated = tyr::tests::try_get_applicable_action_binding(*generator, initial_node, object_repository.view(offer(action, objects)));
            EXPECT_EQ(repeated.status, tyr::planning::ActionBindingStatus::APPLICABLE);
            EXPECT_EQ(repeated.binding, result.binding);
            EXPECT_EQ(count_action_bindings(task), published);
            EXPECT_EQ(tyr::tests::check_action_binding(*generator, initial_node, object_repository.view(offer(action, objects))),
                      tyr::planning::ActionBindingStatus::APPLICABLE);
            EXPECT_EQ(tyr::tests::check_action_binding(*generator, initial_node, result.binding.value()), tyr::planning::ActionBindingStatus::APPLICABLE);
            EXPECT_EQ(count_action_bindings(task), published);
        }
    }

    // Building: successors in builders of the repository's pool, not registered.
    auto unregistered_storage = tyr::tests::Unregistered<Kind> { state_repository.get() };
    auto& list_storage = [&]() -> auto&
    {
        if constexpr (Building)
            return unregistered_storage;
        else
            return *state_repository;
    }();
    auto& callback_storage = list_storage;
    const auto next_storage = [&]() -> auto& { return list_storage; };
    const auto same_node = [](const auto& lhs, const auto& rhs)
    {
        const auto left = tyr::tests::built_state(lhs);
        const auto right = tyr::tests::built_state(rhs);
        return lhs.metric() == rhs.metric() && std::ranges::equal(left.fluent_fact_index_values(), right.fluent_fact_index_values())
               && std::ranges::equal(left.fterm_index_values(formalism::FluentTag {}), right.fterm_index_values(formalism::FluentTag {}));
    };
    const auto num_action_bindings = count_action_bindings(task);
    const auto states_before_streaming = state_repository->template size<::tyr::planning::UnextendedState<Kind>>();
    auto packed_nodes = tyr::tests::OwnedNodeBuilderViewList<Kind> {};
    auto streamed_states = urd::Sequence<std::pair<tyr::planning::UnextendedStateBuilder<Kind>, ygg::float_t>> {};
    size_t streamed = 0;
    // The storage of the successors' builder: the callback's successors share one builder.
    const void* successor_storage = nullptr;
    EXPECT_TRUE(tyr::tests::for_each_successor_node(*source,
                                                    initial_node,
                                                    {},
                                                    callback_storage,
                                                    *axiom_evaluator,
                                                    [&](const auto& successor)
                                                    {
                                                        static_assert(
                                                            std::same_as<std::remove_cvref_t<decltype(successor)>, tyr::planning::OwnedNodeBuilderView<Kind>>);
                                                        if (successor_storage)
                                                        {
                                                            EXPECT_EQ(&urd::record(tyr::tests::built_state(successor).numeric_storage()), successor_storage);
                                                        }
                                                        successor_storage = &urd::record(tyr::tests::built_state(successor).numeric_storage());
                                                        if constexpr (Building)
                                                        {
                                                            auto copy = tyr::tests::heap_state_builder<Kind>();
                                                            copy.assign(tyr::tests::built_state(successor));
                                                            streamed_states.emplace_back(std::move(copy), successor.metric());
                                                        }
                                                        else
                                                            packed_nodes.emplace_back(tyr::planning::keyed_node<Kind>(successor), state_repository.get());
                                                        ++streamed;
                                                        return true;
                                                    }));
    ASSERT_EQ(streamed, 4);
    EXPECT_EQ(count_action_bindings(task), num_action_bindings);
    if constexpr (Building)
    {
        EXPECT_EQ(state_repository->template size<::tyr::planning::UnextendedState<Kind>>(), states_before_streaming);
    }
    const auto expected_packed = tyr::tests::get_kept_successor_nodes(*source, initial_node, {}, *state_repository, *axiom_evaluator);
    // The successors' state builders went back to the pool (checked before the comparisons below, which read the kept
    // nodes' states through builders of the same pool).
    if constexpr (!Building)
    {
        const auto recycled_builder = state_repository->state_builder();
        EXPECT_EQ(&urd::built(recycled_builder->numeric_storage), successor_storage);
    }
    if constexpr (Building)
    {
        ASSERT_EQ(streamed_states.size(), expected_packed.size());
        for (size_t i = 0; i < streamed_states.size(); ++i)
            EXPECT_TRUE(same_node(tyr::tests::node_of_state<Kind>(urd::resolve(streamed_states[i].first, *state_repository), streamed_states[i].second),
                                  tyr::tests::unpacked(expected_packed[i])));
    }
    else
        EXPECT_TRUE(std::ranges::equal(packed_nodes, expected_packed, same_node));  // kept nodes compare by their contents
    EXPECT_EQ(count_action_bindings(task), num_action_bindings);
    const auto all_successors = tyr::tests::get_labeled_successor_nodes(*source, registered_initial, {}, *state_repository, *axiom_evaluator);
    const auto num_states = state_repository->template size<::tyr::planning::UnextendedState<Kind>>();
    const auto all_bindings = tyr::tests::get_applicable_action_bindings(*source, initial_node, {});
    EXPECT_EQ(all_bindings, tyr::tests::get_applicable_action_bindings(*source, registered_initial, {}));
    EXPECT_EQ(state_repository->template size<::tyr::planning::UnextendedState<Kind>>(), num_states);
    for (const auto binding : all_bindings)
    {
        auto expected = tyr::tests::successor_into<Kind>(*state_repository, state_repository->state_builder());
        auto actual = tyr::tests::successor_into<Kind>(*state_repository, state_repository->state_builder());
        EXPECT_TRUE(source->generate_successor(tyr::tests::actions_for(*source, initial_node, binding).actions, binding, *state_repository, actual));
        EXPECT_TRUE(source->generate_successor(tyr::tests::actions_for(*source, registered_initial, binding).actions, binding, *state_repository, expected));
        EXPECT_EQ(tyr::planning::accumulators_of(actual), tyr::planning::accumulators_of(expected));
        EXPECT_EQ(tyr::planning::state_of(actual).delta, tyr::planning::state_of(expected).delta);
        const auto actual_view = urd::resolve(tyr::planning::state_of(actual), *state_repository);
        const auto expected_view = urd::resolve(tyr::planning::state_of(expected), *state_repository);
        EXPECT_TRUE(std::ranges::equal(actual_view.fluent_fact_index_values(), expected_view.fluent_fact_index_values()));
        EXPECT_TRUE(std::ranges::equal(actual_view.numeric_storage().fterm_values(), expected_view.numeric_storage().fterm_values()));
        EXPECT_EQ(state_repository->template size<::tyr::planning::UnextendedState<Kind>>(), num_states);
        EXPECT_TRUE(owned->index.is_none());
    }
    const auto same_successor = [&](const auto& lhs, const auto& rhs)
    { return tyr::tests::same_label(lhs.label(), rhs.label()) && same_node(lhs.node(), rhs.node()); };
    ASSERT_EQ(all_successors.size(), 4);
    auto schemas = tyr::formalism::ActionVariantViewList<LiftedTag> {};
    for (const auto& action_list : { task->formalism_domain().actions(), task->task().domain().actions() })
        schemas.insert(schemas.end(), action_list.begin(), action_list.end());

    for (auto* generator : { source.get(), worker.get() })
    {
        for (const auto action : schemas)
        {
            SCOPED_TRACE(action.name().str());
            auto expected_successors = urd::Sequence<tyr::planning::SuccessorBuilderView<tyr::DeterministicTag, Kind>> {};
            auto expected_nodes = urd::Sequence<tyr::planning::NodeBuilderView<Kind>> {};
            auto expected_bindings = urd::Sequence<tyr::formalism::ActionRowView> {};
            for (const auto& successor : all_successors)
                if (tyr::tests::label_binding(successor.label()).relation().index() == action.index())
                {
                    expected_successors.push_back(successor);
                    expected_nodes.push_back(urd::built_view(successor.node()));
                }
            for (const auto binding : all_bindings)
                if (binding.relation().index() == action.index())
                    expected_bindings.emplace_back(binding);

            EXPECT_TRUE(std::ranges::is_permutation(tyr::tests::get_labeled_successor_nodes(*generator,
                                                                                            initial_node,
                                                                                            { .action = action, .accept = {}, .stop = {} },
                                                                                            list_storage,
                                                                                            *axiom_evaluator),
                                                    expected_successors,
                                                    same_successor));
            EXPECT_TRUE(std::ranges::is_permutation(
                tyr::tests::get_successor_nodes(*generator, initial_node, { .action = action, .accept = {}, .stop = {} }, list_storage, *axiom_evaluator),
                expected_nodes,
                same_node));
            EXPECT_TRUE(std::ranges::is_permutation(
                tyr::tests::get_applicable_action_bindings(*generator, initial_node, { .action = action, .accept = {}, .stop = {} }),
                expected_bindings));

            auto successors = tyr::tests::get_labeled_successor_nodes(*source, initial_node, {}, list_storage, *axiom_evaluator);
            auto nodes = tyr::tests::get_successor_nodes(*source, initial_node, {}, list_storage, *axiom_evaluator);
            auto bindings = all_bindings;
            tyr::tests::get_labeled_successor_nodes(*generator,
                                                    initial_node,
                                                    { .action = action, .accept = {}, .stop = {} },
                                                    list_storage,
                                                    *axiom_evaluator,
                                                    successors);
            tyr::tests::get_successor_nodes(*generator, initial_node, { .action = action, .accept = {}, .stop = {} }, list_storage, *axiom_evaluator, nodes);
            tyr::tests::get_applicable_action_bindings(*generator, initial_node, { .action = action, .accept = {}, .stop = {} }, bindings);
            EXPECT_TRUE(std::ranges::is_permutation(successors, expected_successors, same_successor));
            EXPECT_TRUE(std::ranges::is_permutation(nodes, expected_nodes, same_node));
            EXPECT_TRUE(std::ranges::is_permutation(bindings, expected_bindings));

            size_t schema_streamed = 0;
            EXPECT_TRUE(tyr::tests::for_each_labeled_successor_node(
                *generator,
                initial_node,
                { .action = action, .accept = {}, .stop = {} },
                callback_storage,
                *axiom_evaluator,
                [&](const auto& successor)
                {
                    static_assert(
                        std::same_as<std::remove_cvref_t<decltype(successor)>, tyr::planning::OwnedSuccessorBuilderView<tyr::DeterministicTag, Kind>>);
                    EXPECT_TRUE(same_successor(successor, successors.at(schema_streamed++)));
                    return true;
                }));
            EXPECT_EQ(schema_streamed, successors.size());
            schema_streamed = 0;
            EXPECT_EQ(tyr::tests::for_each_successor_node(*generator,
                                                          initial_node,
                                                          { .action = action, .accept = {}, .stop = {} },
                                                          callback_storage,
                                                          *axiom_evaluator,
                                                          [&](const auto& successor)
                                                          {
                                                              EXPECT_TRUE(same_node(successor, nodes.at(schema_streamed++)));
                                                              return false;
                                                          }),
                      nodes.empty());
            EXPECT_EQ(schema_streamed, nodes.empty() ? 0 : 1);

            auto callback_bindings = urd::Sequence<tyr::formalism::ActionRowView> {};
            auto callback_successors = tyr::tests::OwnedSuccessorBuilderViewList<Kind> {};
            {
                const auto evaluated = tyr::tests::EvaluatedActions<Kind>(*generator, initial_node, { .action = action, .accept = {}, .stop = {} });
                EXPECT_TRUE(tyr::tests::for_each_valid_binding(
                    *generator,
                    evaluated.actions,
                    [&](tyr::planning::ActionBindingView<Kind> borrowed)
                    {
                        const auto binding = tyr::tests::interned_binding<Kind>(*generator, borrowed);
                        callback_bindings.push_back(binding);
                        callback_successors.push_back(
                            tyr::tests::get_labeled_successor_node(*generator, evaluated.actions, binding, next_storage(), *axiom_evaluator));
                        return true;
                    }));
            }
            EXPECT_EQ(callback_bindings, bindings);
            EXPECT_TRUE(std::ranges::equal(callback_successors, successors, same_successor));
            callback_successors.clear();
            {
                // The applicable bindings are computed when they are first enumerated: checking and applying single ones before does not change them.
                const auto single = tyr::tests::EvaluatedActions<Kind>(*generator, initial_node, { .action = action, .accept = {}, .stop = {} });
                for (const auto binding : bindings)
                {
                    EXPECT_EQ(generator->check_action_binding(single.actions, binding), tyr::planning::ActionBindingStatus::APPLICABLE);
                    callback_successors.push_back(
                        tyr::tests::get_labeled_successor_node(*generator, single.actions, binding, next_storage(), *axiom_evaluator));
                }
                for (size_t repetition = 0; repetition < 2; ++repetition)
                {
                    callback_bindings.clear();
                    EXPECT_TRUE(tyr::tests::for_each_valid_binding(*generator,
                                                                   single.actions,
                                                                   [&](tyr::planning::ActionBindingView<Kind> borrowed)
                                                                   {
                                                                       callback_bindings.push_back(tyr::tests::interned_binding<Kind>(*generator, borrowed));
                                                                       return true;
                                                                   }));
                    EXPECT_EQ(callback_bindings, bindings);
                }
            }
            EXPECT_TRUE(std::ranges::equal(callback_successors, successors, same_successor));
            callback_bindings.clear();
            callback_successors.clear();
            size_t inspected = 0;
            {
                const auto evaluated = tyr::tests::EvaluatedActions<Kind>(*generator,
                                                                          initial_node,
                                                                          { .action = action,
                                                                            .accept =
                                                                                [&](auto)
                                                                            {
                                                                                ++inspected;
                                                                                return true;
                                                                            },
                                                                            .stop = [] { return false; } });
                EXPECT_TRUE(tyr::tests::for_each_valid_binding(
                    *generator,
                    evaluated.actions,
                    [&](tyr::planning::ActionBindingView<Kind> binding)
                    {
                        callback_successors.push_back(
                            tyr::tests::get_labeled_successor_node(*generator, evaluated.actions, binding, next_storage(), *axiom_evaluator));
                        const auto retained = tyr::tests::interned_binding<Kind>(*generator, binding);
                        callback_bindings.push_back(retained);
                        return true;
                    }));
            }
            EXPECT_EQ(callback_bindings, bindings);
            EXPECT_TRUE(std::ranges::equal(callback_successors, successors, same_successor));
            if (action.name() == "alias")
            {
                EXPECT_GT(inspected, bindings.size());  // Aliased numeric effects are rejected after the predicate.
            }

            const auto accepts_low = [&](auto binding)
            {
                // A borrowed binding's action may have no pool (no stored types) yet: read its canonical values.
                const auto& values = binding.values();
                return values.empty() || values[0] == (*low).index().value;
            };
            callback_bindings.clear();
            EXPECT_TRUE(tyr::tests::for_each_borrowed_binding(*generator,
                                                              initial_node,
                                                              { .action = action, .accept = accepts_low, .stop = [] { return false; } },
                                                              [&](auto binding)
                                                              {
                                                                  callback_bindings.push_back(tyr::tests::interned_binding<Kind>(*generator, binding));
                                                                  return true;
                                                              }));
            auto filtered_bindings = urd::Sequence<tyr::formalism::ActionRowView> {};
            std::ranges::copy_if(bindings, std::back_inserter(filtered_bindings), accepts_low);
            EXPECT_EQ(callback_bindings, filtered_bindings);

            const auto before_reject = count_action_bindings(task);
            size_t rejected = 0;
            const auto reject = [&](auto)
            {
                ++rejected;
                return false;
            };
            const auto unexpected_callback = [](auto)
            {
                ADD_FAILURE() << "Rejected or cancelled binding reached the callback";
                return true;
            };
            EXPECT_TRUE(tyr::tests::for_each_borrowed_binding(*generator,
                                                              initial_node,
                                                              { .action = action, .accept = reject, .stop = [] { return false; } },
                                                              unexpected_callback));
            EXPECT_EQ(rejected, inspected);
            rejected = 0;
            EXPECT_FALSE(tyr::tests::for_each_borrowed_binding(*generator,
                                                               initial_node,
                                                               { .action = action, .accept = reject, .stop = [] { return true; } },
                                                               unexpected_callback));
            EXPECT_EQ(rejected, 0);
            if (inspected > 1)
            {
                EXPECT_FALSE(tyr::tests::for_each_borrowed_binding(*generator,
                                                                   initial_node,
                                                                   { .action = action, .accept = reject, .stop = [&] { return rejected != 0; } },
                                                                   unexpected_callback));
                EXPECT_EQ(rejected, 1);
            }
            EXPECT_EQ(count_action_bindings(task), before_reject);
            auto borrowed_calls = size_t { 0 };
            EXPECT_EQ(tyr::tests::for_each_borrowed_binding(*generator,
                                                            initial_node,
                                                            { .action = action, .accept = [](auto) { return true; }, .stop = [] { return false; } },
                                                            [&](auto)
                                                            {
                                                                ++borrowed_calls;
                                                                return false;
                                                            }),
                      bindings.empty());
            EXPECT_EQ(borrowed_calls, bindings.empty() ? 0 : 1);
            callback_bindings.clear();
            EXPECT_EQ(tyr::tests::for_each_applicable_action_binding(*generator,
                                                                     initial_node,
                                                                     { .action = action, .accept = {}, .stop = {} },
                                                                     [&](auto binding)
                                                                     {
                                                                         callback_bindings.push_back(binding);
                                                                         return false;
                                                                     }),
                      bindings.empty());
            ASSERT_EQ(callback_bindings.size(), bindings.empty() ? 0 : 1);
            if (!bindings.empty())
            {
                EXPECT_EQ(callback_bindings.front(), bindings.front());
            }

            // Enumerated again (a successor is a builder only: there is no packed one to compare), the same successors.
            const auto again = tyr::tests::get_labeled_successor_nodes(*generator,
                                                                       initial_node,
                                                                       { .action = action, .accept = {}, .stop = {} },
                                                                       *state_repository,
                                                                       *axiom_evaluator);
            EXPECT_TRUE(std::ranges::equal(again, successors, [&](const auto& lhs, const auto& rhs) { return same_successor(lhs, rhs); }));
            packed_nodes = tyr::tests::get_kept_successor_nodes(*generator,
                                                                initial_node,
                                                                { .action = action, .accept = {}, .stop = {} },
                                                                *state_repository,
                                                                *axiom_evaluator);
            EXPECT_TRUE(std::ranges::equal(packed_nodes,
                                           nodes,
                                           [&](const auto& packed, const auto& unpacked) { return same_node(tyr::tests::unpacked(packed), unpacked); }));

            if constexpr (std::same_as<Kind, GroundTag>)
            {
                if (action.name().str() == "dormant")
                {
                    EXPECT_TRUE(std::ranges::none_of(task->task().ground_actions(),
                                                     [&](const auto ground_action)
                                                     { return tyr::formalism::row_of(ground_action).relation().index() == action.index(); }));
                }
            }
        }
        auto callback_successors = tyr::tests::OwnedSuccessorBuilderViewList<Kind> {};
        auto saw_nullary = false;
        {
            // Single-binding work inside an enumeration reads the enumeration's applicable actions.
            const auto evaluated = tyr::tests::EvaluatedActions<Kind>(*generator, initial_node);
            EXPECT_TRUE(tyr::tests::for_each_valid_binding(
                *generator,
                evaluated.actions,
                [&](tyr::planning::ActionBindingView<Kind> borrowed)
                {
                    const auto binding = tyr::tests::interned_binding<Kind>(*generator, borrowed);
                    auto indices = urd::Sequence<urd::index<formalism::Object>> {};
                    for (const auto object : binding.template get<urd::index<formalism::Object>>())
                        indices.emplace_back(object);
                    const auto objects = ObjectIndices(indices);
                    EXPECT_EQ(generator->check_action_binding(evaluated.actions, object_repository.view(offer(binding.relation(), objects))),
                              tyr::planning::ActionBindingStatus::APPLICABLE);
                    EXPECT_EQ(generator->check_action_binding(evaluated.actions, object_repository.view(offer(*offered_alias, ObjectIndices(aliased_indices)))),
                              tyr::planning::ActionBindingStatus::INAPPLICABLE);
                    const auto offered = tyr::tests::try_get_applicable_action_binding(*generator,
                                                                                       evaluated.actions,
                                                                                       object_repository.view(offer(binding.relation(), objects)));
                    EXPECT_EQ(offered.status, tyr::planning::ActionBindingStatus::APPLICABLE);
                    EXPECT_EQ(offered.binding, std::optional(binding));
                    const auto rejected =
                        tyr::tests::try_get_applicable_action_binding(*generator,
                                                                      evaluated.actions,
                                                                      object_repository.view(offer(*offered_alias, ObjectIndices(aliased_indices))));
                    EXPECT_EQ(rejected.status, tyr::planning::ActionBindingStatus::INAPPLICABLE);
                    EXPECT_FALSE(rejected.binding);
                    callback_successors.push_back(
                        tyr::tests::get_labeled_successor_node(*generator, evaluated.actions, binding, next_storage(), *axiom_evaluator));
                    return true;
                }));
            EXPECT_TRUE(std::ranges::equal(callback_successors, all_successors, same_successor));
            callback_successors.clear();
            ASSERT_GT(all_bindings.size(), 1);
            EXPECT_TRUE(tyr::tests::for_each_valid_binding(
                *generator,
                evaluated.actions,
                [&](tyr::planning::ActionBindingView<Kind> binding)
                {
                    const auto action = tyr::formalism::action_of(binding);
                    const auto& values = binding.values();
                    const auto saved = urd::Sequence<ygg::Value>(values.begin(), values.end());
                    const auto count_before_check = count_action_bindings(task);
                    EXPECT_EQ(generator->check_action_binding(evaluated.actions, binding), tyr::planning::ActionBindingStatus::APPLICABLE);
                    EXPECT_EQ(count_action_bindings(task), count_before_check);
                    saw_nullary = saw_nullary || saved.empty();
                    const auto retained = tyr::tests::interned_binding<Kind>(*generator, binding);
                    const auto other = all_bindings.front() == retained ? all_bindings.back() : all_bindings.front();
                    EXPECT_NE(other, retained);
                    EXPECT_EQ(generator->check_action_binding(evaluated.actions, other), tyr::planning::ActionBindingStatus::APPLICABLE);
                    EXPECT_EQ(generator->check_action_binding(evaluated.actions, object_repository.view(offer(*offered_alias, ObjectIndices(aliased_indices)))),
                              tyr::planning::ActionBindingStatus::INAPPLICABLE);
                    const auto offered = tyr::tests::try_get_applicable_action_binding(*generator,
                                                                                       evaluated.actions,
                                                                                       object_repository.view(offer(*offered_valid, ObjectIndices {})));
                    EXPECT_EQ(offered.status, tyr::planning::ActionBindingStatus::APPLICABLE);
                    // All single-binding paths must leave the outer enumeration's borrowed tuple intact.
                    static_cast<void>(tyr::tests::get_successor_node(*generator, evaluated.actions, other, next_storage(), *axiom_evaluator));
                    auto unregistered_successor = tyr::tests::successor_into<Kind>(*state_repository, state_repository->state_builder());
                    static_cast<void>(generator->generate_successor(evaluated.actions, other, *state_repository, unregistered_successor));
                    static_cast<void>(tyr::tests::get_packed_successor_node(*generator, evaluated.actions, other, *state_repository, *axiom_evaluator));
                    EXPECT_EQ(tyr::formalism::action_of(binding), action);
                    EXPECT_TRUE(std::ranges::equal(binding.values(), saved));
                    callback_successors.push_back(
                        tyr::tests::get_labeled_successor_node(*generator, evaluated.actions, binding, next_storage(), *axiom_evaluator));
                    EXPECT_EQ(tyr::tests::interned_binding<Kind>(*generator, binding), retained);
                    return true;
                }));
        }
        EXPECT_TRUE(saw_nullary);
        EXPECT_TRUE(std::ranges::equal(callback_successors, all_successors, same_successor));
        EXPECT_TRUE(std::ranges::is_permutation(tyr::tests::get_applicable_action_bindings(*generator, initial_node, {}), all_bindings));
        EXPECT_TRUE(std::ranges::is_permutation(tyr::tests::get_labeled_successor_nodes(*generator, initial_node, {}, list_storage, *axiom_evaluator),
                                                all_successors,
                                                same_successor));
    }

    if constexpr (std::same_as<Kind, LiftedTag>)
    {
        for (const bool schema_only : { false, true })
        {
            const auto fresh_task = make_lifted_task();
            auto fresh_axioms = tyr::planning::AxiomEvaluator<Kind>::create(fresh_task);
            auto fresh_repository = tyr::planning::StateRepository<Kind>::create(fresh_task);
            auto fresh_generator = tyr::planning::SuccessorGenerator<Kind>::create(fresh_task);
            const auto node = tyr::tests::owned_initial_node(*fresh_repository);
            const auto fresh_actions = fresh_task->formalism_domain().actions();
            const auto alias = std::ranges::find_if(fresh_actions, [](auto action) { return action.name().str() == "alias"; });
            ASSERT_NE(alias, fresh_actions.end());
            ASSERT_EQ(count_action_bindings(fresh_task), 0);
            auto calls = size_t { 0 };
            const auto stop = [&](auto)
            {
                ++calls;
                return false;
            };
            const auto borrowed_exhausted =
                schema_only ? tyr::tests::for_each_borrowed_binding(*fresh_generator, node, { .action = *alias, .accept = {}, .stop = {} }, stop) :
                              tyr::tests::for_each_borrowed_binding(*fresh_generator, node, {}, stop);
            EXPECT_FALSE(borrowed_exhausted);
            EXPECT_EQ(calls, 1);
            EXPECT_EQ(count_action_bindings(fresh_task), 0);
            auto scratch = tyr::tests::Unregistered<Kind> { fresh_repository.get() };
            auto borrowed_state = tyr::tests::heap_state_builder<Kind>();
            borrowed_state.assign(tyr::tests::built_state(node));
            const auto borrowed_node = tyr::tests::node_of_state<Kind>(urd::resolve(borrowed_state, *fresh_repository), node.metric());
            {
                const auto filter = schema_only ? tyr::planning::ActionBindingFilter<Kind> { .action = *alias, .accept = {}, .stop = {} } :
                                                  tyr::planning::ActionBindingFilter<Kind> {};
                const auto evaluated = tyr::tests::EvaluatedActions<Kind>(*fresh_generator, borrowed_node, *fresh_axioms, filter);
                const auto& borrowed_actions = evaluated.actions;
                const auto discard = [&](tyr::planning::ActionBindingView<Kind> binding)
                {
                    EXPECT_EQ(fresh_generator->check_action_binding(borrowed_actions, binding), tyr::planning::ActionBindingStatus::APPLICABLE);
                    EXPECT_EQ(count_action_bindings(fresh_task), 0);
                    static_cast<void>(tyr::tests::get_successor_node(*fresh_generator, borrowed_actions, binding, scratch, *fresh_axioms));
                    EXPECT_EQ(count_action_bindings(fresh_task), 0);
                    return true;
                };
                EXPECT_TRUE(tyr::tests::for_each_valid_binding(*fresh_generator, borrowed_actions, discard));
            }
            EXPECT_EQ(count_action_bindings(fresh_task), 0);
            auto retained = std::optional<tyr::formalism::ActionRowView> {};
            const auto keep_one = [&](tyr::planning::ActionBindingView<Kind> binding)
            {
                retained = tyr::tests::interned_binding<Kind>(*fresh_generator, binding);
                EXPECT_EQ(tyr::tests::interned_binding<Kind>(*fresh_generator, binding), *retained);
                return false;
            };
            EXPECT_FALSE(schema_only ? tyr::tests::for_each_borrowed_binding(*fresh_generator, node, { .action = *alias, .accept = {}, .stop = {} }, keep_one) :
                                       tyr::tests::for_each_borrowed_binding(*fresh_generator, node, {}, keep_one));
            ASSERT_TRUE(retained);
            EXPECT_EQ(count_action_bindings(fresh_task), 1);
            calls = 0;
            const auto exhausted =
                schema_only ? tyr::tests::for_each_applicable_action_binding(*fresh_generator, node, { .action = *alias, .accept = {}, .stop = {} }, stop) :
                              tyr::tests::for_each_applicable_action_binding(*fresh_generator, node, {}, stop);
            EXPECT_FALSE(exhausted);
            EXPECT_EQ(calls, 1);
            EXPECT_EQ(count_action_bindings(fresh_task), 1);
        }
    }

    // Checking a preexisting rejected binding must not publish any additional tuple.
    auto rejected_data = urd::data<ygg::Row<tyr::formalism::ActionVariant<LiftedTag>>> {};
    rejected_data.relation = (*offered_alias).index();
    for (const auto index : aliased_indices)
        rejected_data.values.push_back(index.value);
    const auto count_before_check = count_action_bindings(task);
    EXPECT_EQ(tyr::tests::check_action_binding(*source, initial_node, task->repository()->view(offer(*offered_alias, ObjectIndices(aliased_indices)))),
              tyr::planning::ActionBindingStatus::INAPPLICABLE);
    EXPECT_EQ(count_action_bindings(task), count_before_check);
    const auto rejected_binding = task->repository()->insert(rejected_data).first;
    const auto rejected_count = count_action_bindings(task);
    EXPECT_EQ(tyr::tests::check_action_binding(*source, initial_node, rejected_binding), tyr::planning::ActionBindingStatus::INAPPLICABLE);
    EXPECT_EQ(count_action_bindings(task), rejected_count);
    rejected_data.values.clear();
    for (const auto index : local_indices)
        rejected_data.values.push_back(index.value);
    const auto outside_binding = task->repository()->insert(rejected_data).first;
    const auto outside_count = count_action_bindings(task);
    EXPECT_EQ(tyr::tests::check_action_binding(*source, initial_node, outside_binding), rejected_domain);
    EXPECT_EQ(count_action_bindings(task), outside_count);

    auto foreign_task = make_lifted_task();
    const auto foreign_action = foreign_task->formalism_domain().actions()[0];
    const auto foreign_constants = foreign_task->task().domain().constants();
    const auto foreign_low = std::ranges::find_if(foreign_constants, [](auto object) { return object.name().str() == "low"; });
    ASSERT_NE(foreign_low, foreign_constants.end());
    ASSERT_EQ((*foreign_low).index(), (*low).index());
    ASSERT_NE(&(*foreign_low).context(), &(*low).context());
    EXPECT_THROW(
        tyr::tests::check_action_binding(*source, initial_node, foreign_task->repository()->view(offer(*offered_alias, ObjectIndices(distinct_indices)))),
        std::invalid_argument);
    const auto bindings_before_foreign = count_action_bindings(task);
    const auto foreign_actions = foreign_task->task().domain().actions();
    const auto foreign_alias = std::ranges::find_if(foreign_actions, [](auto action) { return action.name().str() == "alias"; });
    ASSERT_NE(foreign_alias, foreign_actions.end());
    auto foreign_data = urd::data<ygg::Row<tyr::formalism::ActionVariant<LiftedTag>>> {};
    foreign_data.relation = (*foreign_alias).index();
    for (const auto index : distinct_indices)
        foreign_data.values.push_back(index.value);
    // The same binding borrowed (a builder's, as an enumeration hands it out).
    auto foreign_built = urd::builder<ygg::Row<tyr::formalism::ActionVariant<LiftedTag>>, tyr::formalism::Repository> {};
    foreign_built.relation = *foreign_alias;
    for (const auto index : distinct_indices)
        foreign_built.values.push_back(index.value);
    EXPECT_THROW(tyr::tests::check_action_binding(*source, initial_node, foreign_task->repository()->view(foreign_built)), std::invalid_argument);
    const auto foreign_binding = foreign_task->repository()->insert(foreign_data).first;
    EXPECT_THROW(tyr::tests::check_action_binding(*source, initial_node, foreign_binding), std::invalid_argument);
    if constexpr (std::same_as<Kind, LiftedTag>)
    {
        const auto borrowed_foreign = foreign_task->repository()->view(foreign_built);
        EXPECT_THROW(tyr::tests::get_successor_node(*source, initial_node, borrowed_foreign, callback_storage, *axiom_evaluator), std::invalid_argument);
        auto malformed = urd::builder<ygg::Row<tyr::formalism::ActionVariant<LiftedTag>>, tyr::formalism::Repository> {};
        malformed.relation = *offered_alias;
        const auto borrowed_malformed = task->repository()->view(malformed);
        EXPECT_THROW(tyr::tests::get_successor_node(*source, initial_node, borrowed_malformed, callback_storage, *axiom_evaluator), std::invalid_argument);
        malformed.values.push_back(invalid_indices[0].value);
        malformed.values.push_back(invalid_indices[1].value);
        // No relation (the empty child): no action schema of the source repository.
        malformed.relation = decltype(malformed.relation) {};
        EXPECT_THROW(tyr::tests::get_successor_node(*source, initial_node, borrowed_malformed, callback_storage, *axiom_evaluator), std::invalid_argument);
    }
    EXPECT_THROW(
        tyr::tests::for_each_borrowed_binding(*source, initial_node, { .action = foreign_action, .accept = {}, .stop = {} }, [](auto) { return true; }),
        std::invalid_argument);
    EXPECT_THROW(tyr::tests::try_get_applicable_action_binding(*source,
                                                               initial_node,
                                                               foreign_task->repository()->view(offer(*offered_alias, ObjectIndices(distinct_indices)))),
                 std::invalid_argument);
    EXPECT_THROW(tyr::tests::try_get_applicable_action_binding(*source, initial_node, object_repository.view(offer(foreign_action, ObjectIndices {}))),
                 std::invalid_argument);
    EXPECT_EQ(count_action_bindings(task), bindings_before_foreign);
    EXPECT_THROW(tyr::tests::get_applicable_action_bindings(*source, initial_node, { .action = foreign_action, .accept = {}, .stop = {} }),
                 std::invalid_argument);
    EXPECT_THROW(tyr::tests::check_action_binding(*source, initial_node, object_repository.view(offer(foreign_action, ObjectIndices {}))),
                 std::invalid_argument);
    EXPECT_THROW(tyr::tests::get_successor_nodes(*source, initial_node, { .action = foreign_action, .accept = {}, .stop = {} }, list_storage, *axiom_evaluator),
                 std::invalid_argument);
    EXPECT_THROW(
        tyr::tests::get_labeled_successor_nodes(*source, initial_node, { .action = foreign_action, .accept = {}, .stop = {} }, list_storage, *axiom_evaluator),
        std::invalid_argument);
    const auto foreign_same_kind = [&]
    {
        if constexpr (std::same_as<Kind, GroundTag>)
            return foreign_task->instantiate_ground_task().task;
        else
            return foreign_task;
    }();
    const auto foreign_repository = tyr::planning::StateRepository<Kind>::create(foreign_same_kind);
    const auto foreign_node = tyr::tests::node_of_state<Kind>(urd::resolve(*owned, *foreign_repository), initial_node.metric());
    EXPECT_THROW(tyr::tests::get_applicable_action_bindings(*source, foreign_node, {}), std::invalid_argument);
    EXPECT_THROW(tyr::tests::for_each_borrowed_binding(*source, foreign_node, {}, [](auto) { return true; }), std::invalid_argument);
    EXPECT_THROW(tyr::tests::check_action_binding(*source, foreign_node, all_bindings.front()), std::invalid_argument);
    EXPECT_THROW(tyr::tests::check_action_binding(*source, foreign_node, object_repository.view(offer(*offered_valid, ObjectIndices {}))),
                 std::invalid_argument);
    EXPECT_THROW(tyr::tests::try_get_applicable_action_binding(*source, foreign_node, object_repository.view(offer(*offered_valid, ObjectIndices {}))),
                 std::invalid_argument);
    EXPECT_EQ(count_action_bindings(task), bindings_before_foreign);
    EXPECT_THROW(tyr::tests::get_successor_nodes(*source, foreign_node, {}, unregistered_storage, *axiom_evaluator), std::invalid_argument);
    ASSERT_FALSE(all_bindings.empty());
    auto out = tyr::tests::successor_into<Kind>(*state_repository, state_repository->state_builder());
    EXPECT_THROW(
        source->generate_successor(tyr::tests::actions_for(*source, foreign_node, all_bindings.front()).actions, all_bindings.front(), *state_repository, out),
        std::invalid_argument);
}

/// Two ApplicableActions alive at once (all actions, and one schema's): each enumerates what it enumerates alone.
template<TaskKind Kind>
void expect_live_applicable_actions_are_independent()
{
    auto lifted_task = tyr::planning::Task<LiftedTag>::create(
        tyr::formalism::Parser(task_fixture(kEffectValidityDomain)).parse_task(task_fixture("effect-validity/schema-successors.pddl")));
    const auto task = [&]
    {
        if constexpr (std::same_as<Kind, GroundTag>)
            return lifted_task->instantiate_ground_task().task;
        else
            return lifted_task;
    }();
    ASSERT_TRUE(task);
    auto axiom_evaluator = tyr::planning::AxiomEvaluator<Kind>::create(task);
    auto state_repository = tyr::planning::StateRepository<Kind>::create(task);
    auto generator = tyr::planning::SuccessorGenerator<Kind>::create(task);
    const auto initial = tyr::tests::owned_initial_node(*state_repository);
    const auto node =
        tyr::tests::owned_node(*state_repository, tyr::planning::keyed_node<Kind>(tyr::tests::built_state(initial).pack().index(), initial.metric()));
    const auto actions = task->task().domain().actions();
    const auto valid = std::ranges::find_if(actions, [](auto action) { return action.name().str() == "valid"; });
    ASSERT_NE(valid, actions.end());
    const auto filter_valid = [&] { return tyr::planning::ActionBindingFilter<Kind> { *valid, {}, {} }; };
    const auto count = [&](const tyr::planning::ApplicableActions<Kind>& applicable)
    {
        auto result = size_t { 0 };
        generator->for_each_applicable_action_binding(applicable,
                                                      [&](tyr::planning::ActionBindingView<Kind>)
                                                      {
                                                          ++result;
                                                          return true;
                                                      });
        return result;
    };
    const auto all_alone = count(EvaluatedActions<Kind>(*generator, node).actions);
    const auto valid_alone = count(EvaluatedActions<Kind>(*generator, node, filter_valid()).actions);
    ASSERT_GT(all_alone, valid_alone);
    ASSERT_GT(valid_alone, 0);

    const auto all = EvaluatedActions<Kind>(*generator, node);
    const auto only_valid = EvaluatedActions<Kind>(*generator, node, filter_valid());
    EXPECT_EQ(count(all.actions), all_alone);
    EXPECT_EQ(count(only_valid.actions), valid_alone);
}

}  // namespace tyr::tests

#endif
