// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/object_data.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/predicate_data.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11/detail/mp_list.hpp>
#include <concepts>
#include <gtest/gtest.h>
#include <stdexcept>
#include <string>
#include <urd/elements/copy.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <utility>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_data.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formalism/values.hpp>

template<typename Relation, typename Repository>
struct RowPublicView;

template<>
struct RowPublicView<tyr::formalism::Rule<::tyr::LiftedTag>, tyr::formalism::Repository>
{
    using type = tyr::formalism::RuleRowView;
};

template<tyr::formalism::FactKind T>
struct RowPublicView<tyr::formalism::Predicate<T>, tyr::formalism::Repository>
{
    using type = tyr::formalism::PredicateRowView<T>;
};

template<tyr::formalism::FactKind T>
struct RowPublicView<tyr::formalism::Function<T>, tyr::formalism::Repository>
{
    using type = tyr::formalism::FunctionRowView<T>;
};

template<>
struct RowPublicView<tyr::formalism::ActionVariant<::tyr::LiftedTag>, tyr::formalism::Repository>
{
    using type = tyr::formalism::ActionRowView;
};

template<>
struct RowPublicView<tyr::formalism::Axiom<::tyr::LiftedTag>, tyr::formalism::Repository>
{
    using type = tyr::formalism::AxiomRowView;
};

template<typename Relation, typename Repository>
concept RowContract =
    requires(const Repository& repository, urd::key<Relation, ygg::Row<Relation>> index) { repository.view(index); }
    && std::totally_ordered<urd::key<Relation, ygg::Row<Relation>>> && std::totally_ordered<urd::data<ygg::Row<Relation>>>
    && std::totally_ordered<ygg::RowView<Relation, Repository>>
    && std::same_as<ygg::RowView<Relation, Repository>, typename RowPublicView<Relation, Repository>::type>
    && requires(urd::key<Relation, ygg::Row<Relation>>& index, urd::data<ygg::Row<Relation>>& data, const ygg::RowView<Relation, Repository>& view) {
           index.template get<Relation>();
           index.template get<ygg::Row<Relation>>();
           data.relation;
           data.values;
           view.values();
           view.relation();
           view.template get<urd::index<tyr::formalism::Object>>();
           view.get(0);
           view.relation().index();
       };

template<typename Repository, typename... Relations>
consteval bool row_contracts(boost::mp11::mp_list<Relations...>)
{ return (RowContract<Relations, Repository> && ...); }

static_assert(row_contracts<tyr::formalism::Repository>(tyr::formalism::RelationRepositoryTypes {}));

using Binding = ygg::Row<tyr::formalism::Predicate<tyr::formalism::StaticTag>>;
static_assert(std::same_as<Binding, ygg::Row<tyr::formalism::Predicate<tyr::formalism::StaticTag>>>);

// A row copied into another repository: its relation copied (at another index there), its values as they are (its
// objects name the same objects in both: they are interned alike, as the layers of one task share theirs).
TEST(TyrFormalismPlanningCopy, CopiesBindingRelationsAndKeepsTheirValues)
{
    auto source = tyr::formalism::Repository();
    auto destination = tyr::formalism::Repository();
    const auto insert = []<typename T>(auto& repository, urd::data<T> data) { return repository.insert(data).first; };

    const auto source_a = insert(source, urd::data<tyr::formalism::Object>(std::string("a")));
    const auto destination_a = insert(destination, urd::data<tyr::formalism::Object>(std::string("a")));
    ASSERT_EQ(source_a.index(), destination_a.index());

    using Predicate = tyr::formalism::Predicate<tyr::formalism::FluentTag>;
    const auto source_predicate = insert(source, urd::data<Predicate>(std::string("p"), 1));
    (void) insert(source, urd::data<Predicate>(std::string("q"), 1));
    (void) insert(destination, urd::data<Predicate>(std::string("q"), 1));
    const auto destination_predicate = insert(destination, urd::data<Predicate>(std::string("p"), 1));
    ASSERT_NE(source_predicate.index(), destination_predicate.index());

    auto binding_data = urd::data<ygg::Row<Predicate>> {};
    binding_data.relation = source_predicate.index();
    binding_data.values.push_back(source_a.index().value);
    const auto source_binding = insert(source, std::move(binding_data));

    auto builder = tyr::formalism::Builder {};
    const auto copied = destination.view(urd::copy(source_binding, destination, builder));
    EXPECT_EQ(copied.relation(), destination_predicate);
    ASSERT_EQ(copied.template resolve<tyr::formalism::Object>().size(), 1);
    EXPECT_EQ(copied.template resolve<tyr::formalism::Object>()[0], destination_a);
    EXPECT_EQ(urd::copy(source_binding, destination, builder), copied.index());  // interned once
    EXPECT_EQ(urd::copy(copied, destination, builder), copied.index());          // its own
}

TEST(TyrFormalismPlanningRepository, SharedInterningPreservesBindingObjectOrder)
{
    auto repository = tyr::formalism::Repository();
    auto builder = tyr::formalism::Builder {};
    auto a_data = urd::data<tyr::formalism::Object>(std::string("a"));
    auto b_data = urd::data<tyr::formalism::Object>(std::string("b"));
    const auto a = repository.insert(a_data).first;
    const auto b = repository.insert(b_data).first;
    using Predicate = tyr::formalism::Predicate<tyr::formalism::StaticTag>;
    auto predicate_data = urd::data<Predicate>(std::string("p"), 2);
    const auto predicate = repository.insert(predicate_data).first;

    auto data = tyr::formalism::checkout<ygg::Row<Predicate>>(builder);
    data->relation = predicate;
    data->values.push_back(b.index().value);
    data->values.push_back(a.index().value);
    const auto [binding, inserted] = repository.insert(*data, builder);
    ASSERT_TRUE(inserted);
    EXPECT_EQ(binding.relation(), predicate);
    ASSERT_EQ(binding.template resolve<tyr::formalism::Object>().size(), 2);
    EXPECT_EQ(binding.template resolve<tyr::formalism::Object>()[0], b);
    EXPECT_EQ(binding.template resolve<tyr::formalism::Object>()[1], a);
    EXPECT_EQ(binding.type(0), ygg::type_id<urd::index<tyr::formalism::Object>>);
    EXPECT_THROW((void) binding.template get<double>(0), std::invalid_argument);  // an object column

    const auto [duplicate, duplicate_inserted] = repository.insert(*data, builder);
    EXPECT_FALSE(duplicate_inserted);
    EXPECT_EQ(duplicate, binding);
    std::swap(data->values[0], data->values[1]);
    const auto [reversed, reversed_inserted] = repository.insert(*data, builder);
    EXPECT_TRUE(reversed_inserted);
    EXPECT_NE(reversed, binding);
    EXPECT_EQ(reversed.template resolve<tyr::formalism::Object>()[0], a);
    EXPECT_EQ(reversed.template resolve<tyr::formalism::Object>()[1], b);
}
