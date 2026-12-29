// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "planning/parser.hpp"
#include "planning/states/state_builders.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/states/unextended_state_data.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <concepts>
#include <gtest/gtest.h>
#include <stdexcept>
#include <utility>

using Entity = tyr::planning::UnextendedState<tyr::GroundTag>;
using Index = urd::index<Entity>;
using Data = urd::data<Entity>;
using Builder = urd::builder<Entity, tyr::planning::StateRepository<tyr::GroundTag>>;
using View = tyr::planning::SharedUnextendedStateBuilderView<tyr::GroundTag>;

static_assert(std::totally_ordered<Data>);
static_assert(std::totally_ordered<View>);
static_assert(tyr::planning::IterableStateConcept<View>);
static_assert(tyr::planning::IterableViewStateConcept<View>);
static_assert(!tyr::planning::ExtendedStateViewConcept<View, tyr::GroundTag>);
static_assert(tyr::planning::ExtendedStateViewConcept<tyr::planning::ExtendedStateBuilderView<tyr::GroundTag>, tyr::GroundTag>);
static_assert(requires(const Data& data, const tyr::planning::UnextendedStateBuilderView<tyr::GroundTag>& building, const View& view) {
    data.index;
    data.fact_storage;
    data.numeric_storage;
    building.fluent_fact_index_values();
    building.fact_storage().atoms();
    building.numeric_storage().fterm_values();
    view.pack().index();
    view.atom_indices(::tyr::formalism::StaticTag {});
    view.fluent_fact_index_values();
    view.atom_indices(tyr::formalism::FluentTag {});
    view.fterm_index_values(tyr::formalism::StaticTag {});
    view.fterm_index_values(tyr::formalism::FluentTag {});
    view.atoms(::tyr::formalism::StaticTag {});
    view.fluent_facts();
    view.fterm_values(tyr::formalism::StaticTag {});
    view.fterm_values(tyr::formalism::FluentTag {});
    view.context();
    view.fact_storage();
});

TEST(TyrPlanningGroundStateTest, ClearResetsRegistrationWithoutReallocatingVectorStorage)
{
    auto builder = tyr::tests::heap_state_builder<tyr::GroundTag>();
    builder.set(Index(7));
    builder.resize_fluent_facts(64);
    urd::built(builder.numeric_storage).values.resize(64);
    const auto fact_capacity = urd::built(builder.fact_storage).values.capacity();
    const auto numeric_capacity = urd::built(builder.numeric_storage).values.capacity();

    builder.clear();

    EXPECT_TRUE(builder.index.is_none());
    EXPECT_EQ(urd::built(builder.fact_storage).values.capacity(), fact_capacity);
    EXPECT_EQ(urd::built(builder.numeric_storage).values.capacity(), numeric_capacity);
}

TEST(TyrPlanningGroundStateTest, BuilderRegistrationReusesOwnedBuffers)
{
    const auto make_task = [&]
    {
        const auto lifted =
            tyr::planning::Task<tyr::LiftedTag>::create(tyr::formalism::Parser(tyr::tests::task_fixture("borrowed-state/domain.pddl"))
                                                            .parse_task(tyr::tests::task_fixture("borrowed-state/borrowed-state-problem.pddl")));
        return lifted->instantiate_ground_task().task;
    };
    const auto task = make_task();
    ASSERT_TRUE(task);
    auto axioms = tyr::planning::AxiomEvaluator<tyr::GroundTag>::create(task);
    auto source_repository = tyr::planning::StateRepository<tyr::GroundTag>::create(task);
    const auto initial = source_repository->share(source_repository->initial_state());
    auto source = tyr::tests::heap_state_builder<tyr::GroundTag>();
    source.assign(initial);
    source.set(Index {});
    const auto borrowed = urd::resolve(source, *source_repository);
    auto target = tyr::planning::StateRepository<tyr::GroundTag>::create(task);
    auto warm = target->state_builder();
    urd::built(warm->numeric_storage).values.reserve(64);
    const auto slot = warm.get();
    const auto buffer = std::ranges::data(urd::built(warm->numeric_storage).values);
    const auto capacity = urd::built(warm->numeric_storage).values.capacity();
    warm = {};

    const auto retained = target->share(target->insert(borrowed));
    EXPECT_EQ(&retained.numeric_storage().values(), &urd::built(slot->numeric_storage).values);
    EXPECT_EQ(std::ranges::data(retained.numeric_storage().values()), buffer);
    EXPECT_EQ(retained.numeric_storage().values().capacity(), capacity);
    EXPECT_TRUE(source.index.is_none());
    EXPECT_TRUE(std::ranges::equal(borrowed.fluent_fact_index_values(), initial.fluent_fact_index_values()));
    EXPECT_TRUE(std::ranges::equal(borrowed.numeric_storage().fterm_values(), initial.fterm_index_values(tyr::formalism::FluentTag {})));
    EXPECT_EQ(target->share(target->insert(borrowed)), retained);
    EXPECT_EQ(target->size<::tyr::planning::UnextendedState<::tyr::GroundTag>>(), 1);
    auto foreign = tyr::planning::StateRepository<tyr::GroundTag>::create(make_task());
    EXPECT_THROW(static_cast<void>(foreign->share(foreign->insert(borrowed))), std::invalid_argument);
    EXPECT_EQ(foreign->size<::tyr::planning::UnextendedState<::tyr::GroundTag>>(), 0);

    source.clear();
    EXPECT_TRUE(std::ranges::equal(retained.fluent_fact_index_values(), initial.fluent_fact_index_values()));
    // Extended, both have the same derived atoms, and an extended state outlives the evaluator.
    const auto extended = tyr::tests::extended_state(initial);
    EXPECT_FALSE(std::ranges::empty(extended.atoms(tyr::formalism::DerivedTag {})));
    EXPECT_TRUE(std::ranges::equal(tyr::tests::extended_state(retained).atom_indices(tyr::formalism::DerivedTag {}),
                                   extended.atom_indices(tyr::formalism::DerivedTag {})));
    EXPECT_EQ(extended.unextended(), initial);
    EXPECT_TRUE(std::ranges::equal(retained.fterm_index_values(tyr::formalism::FluentTag {}), initial.fterm_index_values(tyr::formalism::FluentTag {})));
}

TEST(TyrPlanningGroundStateTest, FluentAtomMembershipDistinguishesMutexValues)
{
    const auto lifted =
        tyr::planning::Task<tyr::LiftedTag>::create(tyr::formalism::Parser(tyr::tests::task_fixture("mutex-membership/domain.pddl"))
                                                        .parse_task(tyr::tests::task_fixture("mutex-membership/mutex-membership-problem.pddl")));
    const auto task = lifted->instantiate_ground_task().task;
    ASSERT_TRUE(task);
    auto axioms = tyr::planning::AxiomEvaluator<tyr::GroundTag>::create(task);
    auto repository = tyr::planning::StateRepository<tyr::GroundTag>::create(task);
    auto generator = tyr::planning::SuccessorGenerator<tyr::GroundTag>::create(task);
    const auto initial = repository->share(repository->initial_state());
    const auto successors =
        tyr::tests::get_labeled_successor_nodes(*generator, tyr::tests::node_of_state<tyr::GroundTag>(initial, 0), {}, *repository, *axioms);
    ASSERT_EQ(successors.size(), 1);
    const auto target = tyr::tests::built_state(successors[0].node());
    const auto source_atom = *initial.atoms(tyr::formalism::FluentTag {}).begin();
    const auto target_atom = *target.atoms(tyr::formalism::FluentTag {}).begin();
    const auto source_fact = std::as_const(*task->fdr_context()).fact(source_atom);
    const auto target_fact = std::as_const(*task->fdr_context()).fact(target_atom);
    ASSERT_TRUE(source_fact && target_fact);
    ASSERT_EQ(source_fact.value().variable(), target_fact.value().variable());
    ASSERT_NE(source_fact.value().value(), target_fact.value().value());

    EXPECT_TRUE(initial.test(source_atom));
    EXPECT_FALSE(initial.test(target_atom));
    EXPECT_FALSE(target.test(source_atom));
    EXPECT_TRUE(target.test(target_atom));
    auto target_builder = tyr::tests::heap_state_builder<tyr::GroundTag>();
    target_builder.assign(target);
    const auto borrowed = urd::resolve(target_builder, target.context());
    EXPECT_FALSE(borrowed.test(source_atom));
    EXPECT_TRUE(borrowed.test(target_atom));
}
