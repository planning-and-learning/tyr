// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/parser.hpp"
#include "tyr/formalism/planning/action_data.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/variable_data.hpp"

#include <concepts>
#include <fmt/format.h>
#include <gtest/gtest.h>
#include <string>
#include <urd/elements/copy.hpp>
#include <variant>
#include <yggdrasil/formalism/copy.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formatting/cista_formatters.hpp>

namespace tyr::tests::planning_action
{

namespace lifted_tests
{

using ActionIndex = urd::index<tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>>;
using ActionData = urd::data<tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>>;
using ActionView = urd::index_view<tyr::formalism::Action<::tyr::LiftedTag, ::tyr::DeterministicTag>, tyr::formalism::Repository>;

static_assert(std::constructible_from<ActionIndex, ygg::uint_t>);
static_assert(std::totally_ordered<ActionIndex>);
static_assert(std::totally_ordered<ActionData>);
static_assert(std::totally_ordered<ActionView>);
static_assert(std::same_as<ActionView, tyr::formalism::ActionView<::tyr::LiftedTag, ::tyr::DeterministicTag>>);
static_assert(requires(ActionData& data) {
    data.index;
    data.name;
    data.original_name;
    data.variables;
    data.original_arity;
    data.condition;
    data.effects;
    { data == data } -> std::same_as<bool>;
});
static_assert(requires(const ActionView& view) {
    view.index();
    view.name();
    view.original_name();
    view.original_arity();
    view.arity();
    view.variables();
    view.condition();
    view.effects();
    { view == view } -> std::same_as<bool>;
    { view < view } -> std::same_as<bool>;
});

TEST(TyrFormalismPlanningAction, PreservesOriginalArityAfterNormalization)
{
    const auto parser = tyr::formalism::Parser(task_fixture("witness/domain.pddl"));
    const auto domain = parser.domain();
    auto num_actions = 0;
    tyr::formalism::for_each_action(domain.domain(),
                                    [&](auto action)
                                    {
                                        ++num_actions;
                                        EXPECT_EQ(action.original_arity(), 1);
                                        EXPECT_EQ(action.arity(), 2);
                                    });
    ASSERT_EQ(num_actions, 1);
    EXPECT_EQ(domain.domain().actions().front().arity(), 2);
}

TEST(TyrFormalismPlanningAction, FormatsBinding)
{
    auto repository = tyr::formalism::Repository();

    auto variable_data = urd::data<tyr::formalism::Variable>(std::string("?internal"));
    const auto [variable, variable_created] = repository.insert(variable_data);
    ASSERT_TRUE(variable_created);

    auto action_data = ActionData {};
    action_data.name = "move-internal";
    action_data.original_name = "move";
    action_data.variables.push_back(variable.index());
    action_data.original_arity = 0;
    const auto [action, action_created] = repository.insert(action_data);
    ASSERT_TRUE(action_created);
    auto variant_data = urd::data<tyr::formalism::ActionVariant<::tyr::LiftedTag>>(tyr::formalism::ActionIndexVariant<::tyr::LiftedTag>(action.index()));
    const auto [variant, variant_created] = repository.insert(variant_data);
    ASSERT_TRUE(variant_created);

    auto object_data = urd::data<tyr::formalism::Object>(std::string("truck"));
    const auto [object, object_created] = repository.insert(object_data);
    ASSERT_TRUE(object_created);

    auto binding_data = urd::data<ygg::Row<tyr::formalism::ActionVariant<::tyr::LiftedTag>>> {};
    binding_data.relation = variant.index();
    binding_data.values.push_back(object.index().value);
    const auto [binding, binding_created] = repository.insert(binding_data);
    ASSERT_TRUE(binding_created);

    EXPECT_EQ(fmt::format("{}", binding), "(move-internal truck)");
    EXPECT_EQ(fmt::format("{}", std::make_pair(binding, tyr::formalism::PlanFormatting {})), "(move)");
}

// A binding copied into another repository: its action copied with its closure (at other indices there), its objects
// copied as children (the same objects by name, at other indices there).
TEST(TyrFormalismPlanningCopy, CopiesActionClosureAndBindingObjects)
{
    const auto parser = tyr::formalism::Parser(task_fixture("transfer/domain.pddl"));
    const auto domain = parser.domain();
    const auto source_action = domain.domain().actions().front();
    auto source = tyr::formalism::Repository(&source_action.context());
    auto destination = tyr::formalism::Repository();
    auto object_data = urd::data<tyr::formalism::Object>(std::string("truck"));
    const auto source_object = source.insert(object_data).first;
    object_data.name = "padding";
    (void) destination.insert(object_data);
    auto function_data = urd::data<tyr::formalism::Function<tyr::formalism::FluentTag>>(std::string("padding"), 1);
    (void) destination.insert(function_data);
    auto predicate_data = urd::data<tyr::formalism::Predicate<tyr::formalism::FluentTag>>(std::string("padding"), 1);
    (void) destination.insert(predicate_data);
    auto variable_data = urd::data<tyr::formalism::Variable>(std::string("?padding"));
    (void) destination.insert(variable_data);
    auto binding_data = urd::data<ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>> {};
    binding_data.relation = source_action.index();
    binding_data.values.push_back(source_object.index().value);
    const auto binding = source.insert(binding_data).first;

    auto builder = tyr::formalism::Builder {};
    const auto copied_binding = destination.view(urd::copy(binding, destination, builder));
    const auto copied = copied_binding.relation();
    const auto deterministic = [](tyr::formalism::ActionVariantView<tyr::LiftedTag> action)
    { return std::get<tyr::formalism::ActionView<tyr::LiftedTag, tyr::DeterministicTag>>(action.variant()); };
    EXPECT_EQ(&copied.context(), &destination);
    EXPECT_EQ(deterministic(copied).original_name(), deterministic(source_action).original_name());
    EXPECT_EQ(deterministic(copied).original_arity(), deterministic(source_action).original_arity());
    EXPECT_EQ(fmt::format("{}", copied), fmt::format("{}", source_action));
    EXPECT_NE(deterministic(copied).variables().front().index(), deterministic(source_action).variables().front().index());
    EXPECT_NE(copied_binding.value(0), binding.value(0));
    EXPECT_EQ(copied_binding.template resolve<tyr::formalism::Object>(0).name(), "truck");
    EXPECT_EQ(urd::copy(binding, destination, builder), copied_binding.index());  // interned once
}

}

namespace ground_tests
{

using GroundActionIndex = urd::index<tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>>;
using GroundActionData = urd::data<tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>>;
using GroundActionView = urd::index_view<tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>, tyr::formalism::Repository>;

static_assert(std::constructible_from<GroundActionIndex, ygg::uint_t>);
static_assert(std::totally_ordered<GroundActionIndex>);
static_assert(std::totally_ordered<GroundActionData>);
static_assert(std::totally_ordered<GroundActionView>);
static_assert(std::same_as<GroundActionView, tyr::formalism::ActionView<::tyr::GroundTag, ::tyr::DeterministicTag>>);
static_assert(requires(GroundActionData& data) {
    data.index;
    data.row;
    data.condition;
    data.effects;
    { data == data } -> std::same_as<bool>;
});
static_assert(requires(const GroundActionView& view) {
    view.index();
    view.action();
    view.row();
    view.row().template resolve<tyr::formalism::Object>();
    view.row().relation().index();
    view.condition();
    view.effects();
    { view == view } -> std::same_as<bool>;
    { view < view } -> std::same_as<bool>;
});

}

}  // namespace tyr::tests::planning_action
