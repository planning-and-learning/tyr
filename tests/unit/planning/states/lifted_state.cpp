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
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"
#include "tyr/planning/states/storages/lifted/fact_storage_builder.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/states/unextended_state_data.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <concepts>
#include <gtest/gtest.h>
#include <stdexcept>

using Entity = tyr::planning::UnextendedState<tyr::LiftedTag>;
using Index = urd::index<Entity>;
using Data = urd::data<Entity>;
using Builder = urd::builder<Entity, tyr::planning::StateRepository<tyr::LiftedTag>>;
using View = tyr::planning::SharedUnextendedStateBuilderView<tyr::LiftedTag>;

static_assert(std::totally_ordered<Data>);
static_assert(std::totally_ordered<View>);
static_assert(tyr::planning::IterableStateConcept<View>);
static_assert(tyr::planning::IterableViewStateConcept<View>);
static_assert(!tyr::planning::ExtendedStateViewConcept<View, tyr::LiftedTag>);
static_assert(tyr::planning::ExtendedStateViewConcept<tyr::planning::ExtendedStateBuilderView<tyr::LiftedTag>, tyr::LiftedTag>);
static_assert(requires(const Data& data, const tyr::planning::UnextendedStateBuilderView<tyr::LiftedTag>& building, const View& view) {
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

TEST(TyrPlanningLiftedStateTest, ClearResetsRegistrationWithoutReallocatingVectorStorage)
{
    auto builder = tyr::tests::heap_state_builder<tyr::LiftedTag>();
    builder.set(Index(7));
    urd::built(builder.numeric_storage).values.resize(64);
    const auto numeric_capacity = urd::built(builder.numeric_storage).values.capacity();

    builder.clear();

    EXPECT_TRUE(builder.index.is_none());
    EXPECT_EQ(urd::built(builder.numeric_storage).values.capacity(), numeric_capacity);
}

TEST(TyrPlanningLiftedStateTest, BuilderRegistrationReusesOwnedBuffers)
{
    const auto make_task = [&]
    {
        const auto lifted =
            tyr::planning::Task<tyr::LiftedTag>::create(tyr::formalism::Parser(tyr::tests::task_fixture("borrowed-state/domain.pddl"))
                                                            .parse_task(tyr::tests::task_fixture("borrowed-state/borrowed-state-problem.pddl")));
        return lifted;
    };
    const auto task = make_task();
    ASSERT_TRUE(task);
    auto axioms = tyr::planning::AxiomEvaluator<tyr::LiftedTag>::create(task);
    auto source_repository = tyr::planning::StateRepository<tyr::LiftedTag>::create(task);
    const auto initial = source_repository->share(source_repository->initial_state());
    auto source = tyr::tests::heap_state_builder<tyr::LiftedTag>();
    source.assign(initial);
    source.set(Index {});
    const auto borrowed = urd::resolve(source, *source_repository);
    auto target = tyr::planning::StateRepository<tyr::LiftedTag>::create(task);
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
    EXPECT_EQ(target->size<::tyr::planning::UnextendedState<::tyr::LiftedTag>>(), 1);
    auto foreign = tyr::planning::StateRepository<tyr::LiftedTag>::create(make_task());
    EXPECT_THROW(static_cast<void>(foreign->share(foreign->insert(borrowed))), std::invalid_argument);
    EXPECT_EQ(foreign->size<::tyr::planning::UnextendedState<::tyr::LiftedTag>>(), 0);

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
