// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_data.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/object_data.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/parameters_data.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/predicate_data.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/variable_data.hpp"

#include <concepts>
#include <fmt/format.h>
#include <gtest/gtest.h>
#include <string>
#include <type_traits>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_data.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::tests::planning_atom
{

namespace lifted_tests
{

template<typename Entity>
concept AtomContract = std::constructible_from<urd::index<Entity>, ygg::uint_t> && std::totally_ordered<urd::index<Entity>>
                       && std::totally_ordered<urd::data<Entity>> && std::totally_ordered<urd::index_view<Entity, tyr::formalism::Repository>>
                       && requires(urd::data<Entity>& data, const urd::index_view<Entity, tyr::formalism::Repository>& view) {
                              data.index;
                              data.predicate;
                              data.terms;
                              { data == data } -> std::same_as<bool>;
                              view.index();
                              view.predicate();
                              view.terms();
                              { view == view } -> std::same_as<bool>;
                              { view < view } -> std::same_as<bool>;
                          };

static_assert(AtomContract<tyr::formalism::Atom<::tyr::LiftedTag, tyr::formalism::StaticTag>>);
static_assert(std::same_as<urd::index_view<tyr::formalism::Atom<::tyr::LiftedTag, tyr::formalism::StaticTag>, tyr::formalism::Repository>,
                           tyr::formalism::AtomView<::tyr::LiftedTag, tyr::formalism::StaticTag>>);
static_assert(AtomContract<tyr::formalism::Atom<::tyr::LiftedTag, tyr::formalism::FluentTag>>);
static_assert(std::same_as<urd::index_view<tyr::formalism::Atom<::tyr::LiftedTag, tyr::formalism::FluentTag>, tyr::formalism::Repository>,
                           tyr::formalism::AtomView<::tyr::LiftedTag, tyr::formalism::FluentTag>>);
static_assert(AtomContract<tyr::formalism::Atom<::tyr::LiftedTag, tyr::formalism::DerivedTag>>);
static_assert(std::same_as<urd::index_view<tyr::formalism::Atom<::tyr::LiftedTag, tyr::formalism::DerivedTag>, tyr::formalism::Repository>,
                           tyr::formalism::AtomView<::tyr::LiftedTag, tyr::formalism::DerivedTag>>);

TEST(TyrFormalismPlanningAtom, PreservesConstructorArguments)
{
    const auto predicate = urd::index<tyr::formalism::Predicate<tyr::formalism::FluentTag>>(3);
    auto terms = tyr::formalism::TermList {};
    terms.emplace_back(tyr::formalism::ParameterPosition(2));

    const auto parameters = urd::index<tyr::formalism::Parameters>(1);
    const auto data = urd::data<tyr::formalism::Atom<::tyr::LiftedTag, tyr::formalism::FluentTag>>(parameters, predicate, std::move(terms));

    EXPECT_EQ(data.parameters, parameters);
    EXPECT_EQ(data.predicate, predicate);
    ASSERT_EQ(data.terms.size(), 1);
    EXPECT_EQ(data.terms.front(), tyr::formalism::Term(tyr::formalism::ParameterPosition(2)));
}

TEST(TyrFormalismPlanningAtom, ExposesRepositoryView)
{
    auto repository = tyr::formalism::Repository();

    auto predicate_data = urd::data<tyr::formalism::Predicate<tyr::formalism::FluentTag>>(std::string("at"), 2);
    const auto [predicate, predicate_created] = repository.insert(predicate_data);
    ASSERT_TRUE(predicate_created);

    auto object_data = urd::data<tyr::formalism::Object>(std::string("truck"));
    const auto [object, object_created] = repository.insert(object_data);
    ASSERT_TRUE(object_created);

    auto variable_data = urd::data<tyr::formalism::Variable>(urd::flat_string(std::string("?x")));
    const auto variable = repository.insert(variable_data).first;
    auto parameters_data = urd::data<tyr::formalism::Parameters> {};
    parameters_data.variables.push_back(variable.index());
    const auto parameters = repository.insert(parameters_data).first;

    auto terms = tyr::formalism::TermList {};
    terms.emplace_back(object.index());
    terms.emplace_back(tyr::formalism::ParameterPosition(0));
    auto atom_data = urd::data<tyr::formalism::Atom<::tyr::LiftedTag, tyr::formalism::FluentTag>>(parameters.index(), predicate.index(), std::move(terms));
    const auto [atom, atom_created] = repository.insert(atom_data);
    ASSERT_TRUE(atom_created);

    EXPECT_EQ(atom.predicate().name(), "at");
    EXPECT_EQ(atom.predicate().arity(), 2);

    const auto atom_terms = atom.terms();
    ASSERT_EQ(atom_terms.size(), 2);
    visit(
        [&](const auto& value)
        {
            using Value = std::decay_t<decltype(value)>;
            if constexpr (std::same_as<Value, tyr::formalism::ObjectView>)
                EXPECT_EQ(value.index(), object.index());
            else
                FAIL() << "Expected ObjectView";
        },
        atom_terms[0]);
    visit(
        [&](const auto& value)
        {
            using Value = std::decay_t<decltype(value)>;
            if constexpr (std::same_as<Value, tyr::formalism::ParameterPosition>)
                EXPECT_EQ(value, tyr::formalism::ParameterPosition(0));
            else
                FAIL() << "Expected ParameterPosition";
        },
        atom_terms[1]);
}

}

namespace ground_tests
{

template<typename Entity>
concept GroundAtomContract = std::constructible_from<urd::index<Entity>, ygg::uint_t> && std::totally_ordered<urd::index<Entity>>
                             && std::totally_ordered<urd::data<Entity>> && std::totally_ordered<urd::index_view<Entity, tyr::formalism::Repository>>
                             && requires(urd::data<Entity>& data, const urd::index_view<Entity, tyr::formalism::Repository>& view) {
                                    data.index;
                                    data.row;
                                    { data == data } -> std::same_as<bool>;
                                    view.index();
                                    view.predicate();
                                    view.row();
                                    view.row().template resolve<tyr::formalism::Object>();
                                    view.row().relation().index();
                                    { view == view } -> std::same_as<bool>;
                                    { view < view } -> std::same_as<bool>;
                                };

static_assert(GroundAtomContract<tyr::formalism::Atom<::tyr::GroundTag, tyr::formalism::StaticTag>>);
static_assert(std::same_as<urd::index_view<tyr::formalism::Atom<::tyr::GroundTag, tyr::formalism::StaticTag>, tyr::formalism::Repository>,
                           tyr::formalism::AtomView<::tyr::GroundTag, tyr::formalism::StaticTag>>);
static_assert(GroundAtomContract<tyr::formalism::Atom<::tyr::GroundTag, tyr::formalism::FluentTag>>);
static_assert(std::same_as<urd::index_view<tyr::formalism::Atom<::tyr::GroundTag, tyr::formalism::FluentTag>, tyr::formalism::Repository>,
                           tyr::formalism::AtomView<::tyr::GroundTag, tyr::formalism::FluentTag>>);
static_assert(GroundAtomContract<tyr::formalism::Atom<::tyr::GroundTag, tyr::formalism::DerivedTag>>);
static_assert(std::same_as<urd::index_view<tyr::formalism::Atom<::tyr::GroundTag, tyr::formalism::DerivedTag>, tyr::formalism::Repository>,
                           tyr::formalism::AtomView<::tyr::GroundTag, tyr::formalism::DerivedTag>>);

TEST(TyrFormalismPlanningGroundAtom, ExposesRepositoryView)
{
    auto repository = tyr::formalism::Repository();

    auto predicate_data = urd::data<tyr::formalism::Predicate<tyr::formalism::FluentTag>>(std::string("at"), 2);
    const auto [predicate, predicate_created] = repository.insert(predicate_data);
    ASSERT_TRUE(predicate_created);

    auto object_data = urd::data<tyr::formalism::Object>(std::string("truck"));
    const auto [object, object_created] = repository.insert(object_data);
    ASSERT_TRUE(object_created);

    auto binding_data = urd::data<ygg::Row<tyr::formalism::Predicate<tyr::formalism::FluentTag>>> {};
    binding_data.relation = predicate.index();
    binding_data.values.push_back(object.index().value);
    binding_data.values.push_back(object.index().value);
    const auto [binding, binding_created] = repository.insert(binding_data);
    ASSERT_TRUE(binding_created);

    auto ground_atom_data = urd::data<tyr::formalism::Atom<::tyr::GroundTag, tyr::formalism::FluentTag>>(binding.index());
    const auto [ground_atom, ground_atom_created] = repository.insert(ground_atom_data);
    ASSERT_TRUE(ground_atom_created);

    EXPECT_EQ(ground_atom.predicate().index(), predicate.index());
    const auto objects = ground_atom.row().template resolve<tyr::formalism::Object>();
    ASSERT_EQ(objects.size(), 2);
    EXPECT_EQ(objects[0].index(), object.index());
    EXPECT_EQ(objects[1].index(), object.index());
    EXPECT_EQ(fmt::format("{}", binding), "(at truck truck)");
    EXPECT_EQ(fmt::format("{}", ground_atom), "(at truck truck)");
}

}

}  // namespace tyr::tests::planning_atom
