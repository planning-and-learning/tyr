// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "serialization_fixtures.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "yggdrasil/serialization/dictionaries.hpp"

#include <boost/json.hpp>
#include <gtest/gtest.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::tests
{
namespace
{
TEST(TyrSerialization, DefaultFieldsAndSelectionDoNotEvaluateAccessors)
{
    EXPECT_EQ(ygg::serialization::fields<tyr::formalism::PredicateRowView<tyr::formalism::FluentTag>>(),
              (urd::Store<urd::sequence<std::string>> { "relation", "values" }));
    EXPECT_EQ((ygg::serialization::fields<tyr::formalism::AtomView<LiftedTag, tyr::formalism::FluentTag>>()),
              (urd::Store<urd::sequence<std::string>> { "parameters", "predicate", "terms" }));
    EXPECT_EQ((ygg::serialization::fields<tyr::formalism::AtomView<GroundTag, tyr::formalism::FluentTag>>()),
              (urd::Store<urd::sequence<std::string>> { "row" }));

    auto dictionaries = ygg::serialization::Dictionaries {};
    const auto selected_fields = std::optional<urd::Store<urd::sequence<std::string>>>(std::in_place);
    auto archive = ygg::serialization::Dictionaries::Archive(dictionaries, selected_fields);
    const auto dummy = 0;
    auto writer = ygg::serialization::FieldWriter { &archive, &dummy };
    EXPECT_NO_THROW(writer.field("unused", [](int) -> int { throw std::runtime_error("excluded getter ran"); }));
    EXPECT_TRUE(std::move(archive).take_fields().empty());
}

TEST(TyrSerialization, TaskTagsPreserveSerializationFields)
{
    EXPECT_EQ(ygg::serialization::fields<tyr::formalism::TaskView<LiftedTag>>(),
              (urd::Store<urd::sequence<std::string>> { "name",
                                                        "requirements",
                                                        "domain",
                                                        "derived_predicates",
                                                        "objects",
                                                        "static_atoms",
                                                        "fluent_atoms",
                                                        "static_fterm_values",
                                                        "fluent_fterm_values",
                                                        "total_cost_fterm_value",
                                                        "goal",
                                                        "metric",
                                                        "axioms",
                                                        "timed_literals",
                                                        "constraints",
                                                        "preferences",
                                                        "initial_outcomes",
                                                        "goal_reward" }));
    EXPECT_EQ(ygg::serialization::fields<tyr::formalism::TaskView<GroundTag>>(),
              (urd::Store<urd::sequence<std::string>> { "name",
                                                        "requirements",
                                                        "domain",
                                                        "derived_predicates",
                                                        "objects",
                                                        "static_atoms",
                                                        "fluent_atoms",
                                                        "derived_atoms",
                                                        "static_fterm_values",
                                                        "fluent_fterm_values",
                                                        "total_cost_fterm_value",
                                                        "goal",
                                                        "metric",
                                                        "axioms",
                                                        "timed_literals",
                                                        "constraints",
                                                        "preferences",
                                                        "initial_outcomes",
                                                        "goal_reward",
                                                        "fluent_variables",
                                                        "fluent_facts",
                                                        "ground_actions",
                                                        "deterministic_ground_actions",
                                                        "nondeterministic_ground_actions",
                                                        "probabilistic_ground_actions",
                                                        "general_ground_actions",
                                                        "deterministic_ground_durative_actions",
                                                        "nondeterministic_ground_durative_actions",
                                                        "probabilistic_ground_durative_actions",
                                                        "general_ground_durative_actions",
                                                        "ground_axioms",
                                                        "ground_constraints" }));
    EXPECT_EQ(ygg::serialization::fields<tyr::formalism::PlanningTask<LiftedTag>>(), (urd::Store<urd::sequence<std::string>> { "task", "domain", "path" }));
    EXPECT_EQ(ygg::serialization::fields<tyr::formalism::PlanningTask<GroundTag>>(), (urd::Store<urd::sequence<std::string>> { "task", "domain", "path" }));
}

TEST(TyrSerialization, RegisteredDescendantsAreCollectedOnceAndSnapshotsAreIndependent)
{
    auto repository = tyr::formalism::Repository();
    const auto atom = make_atom(repository, "truck");
    auto dictionaries = ygg::serialization::Dictionaries {};
    dictionaries.register_table<tyr::formalism::AtomView<GroundTag, tyr::formalism::FluentTag>>("atoms", "a");
    dictionaries.register_table<tyr::formalism::PredicateRowView<tyr::formalism::FluentTag>>("bindings", "b");
    dictionaries.register_table<tyr::formalism::PredicateView<tyr::formalism::FluentTag>>("predicates", "p");
    dictionaries.register_table<tyr::formalism::ObjectView>("objects", "o");

    EXPECT_EQ(dictionaries.serialize(atom).as_string(), "a0");
    EXPECT_EQ(dictionaries.serialize(atom).as_string(), "a0");
    const auto atoms = dictionaries.table<tyr::formalism::AtomView<GroundTag, tyr::formalism::FluentTag>>();
    ASSERT_EQ(atoms.size(), 1);
    EXPECT_EQ(atoms[0].as_object().at("row").as_string(), "b0");
    const auto binding = dictionaries.table<tyr::formalism::PredicateRowView<tyr::formalism::FluentTag>>()[0].as_object();
    EXPECT_EQ(binding.at("relation").as_string(), "p0");
    EXPECT_EQ(binding.at("values").as_array()[0].as_string(), "o0");
    auto binding_fields = urd::Store<urd::sequence<std::string>> {};
    for (const auto& field : binding)
        binding_fields.emplace_back(field.key().data(), field.key().size());
    EXPECT_EQ(ygg::serialization::fields<tyr::formalism::PredicateRowView<tyr::formalism::FluentTag>>(), binding_fields);
    EXPECT_EQ(dictionaries.table<tyr::formalism::ObjectView>()[0].as_object().at("name").as_string(), "truck");
    const auto before = dictionaries.tables();
    const auto other = make_atom(repository, "van");
    EXPECT_EQ(dictionaries.serialize(other).as_string(), "a1");
    EXPECT_EQ(before.at("atoms").as_object().at("rows").as_array().size(), 1);
    EXPECT_EQ((dictionaries.table<tyr::formalism::AtomView<GroundTag, tyr::formalism::FluentTag>>().size()), 2);
    EXPECT_EQ(dictionaries.table<tyr::formalism::PredicateView<tyr::formalism::FluentTag>>().size(), 1);
    EXPECT_EQ(dictionaries.tables().at("atoms").as_object().at("prefix").as_string(), "a");
    EXPECT_EQ(boost::json::parse(boost::json::serialize(dictionaries.tables())), dictionaries.tables());
}

TEST(TyrSerialization, FieldSelectionSkipsDescendantsBeforeSerialization)
{
    auto repository = tyr::formalism::Repository();
    const auto binding = make_atom(repository, "truck").row();
    for (const auto& fields : { urd::Store<urd::sequence<std::string>> { "values" }, urd::Store<urd::sequence<std::string>> {} })
    {
        auto dictionaries = ygg::serialization::Dictionaries {};
        dictionaries.register_table<tyr::formalism::PredicateRowView<tyr::formalism::FluentTag>>("bindings", "b", fields);
        dictionaries.register_table<tyr::formalism::PredicateView<tyr::formalism::FluentTag>>("predicates", "p");
        dictionaries.register_table<tyr::formalism::ObjectView>("objects", "o");

        EXPECT_EQ(dictionaries.serialize(binding).as_string(), "b0");
        EXPECT_EQ(dictionaries.serialize(binding).as_string(), "b0");
        const auto rows = dictionaries.table<tyr::formalism::PredicateRowView<tyr::formalism::FluentTag>>();
        ASSERT_EQ(rows.size(), 1);
        EXPECT_EQ(rows[0].as_object().size(), fields.size());
        EXPECT_TRUE(dictionaries.table<tyr::formalism::PredicateView<tyr::formalism::FluentTag>>().empty());
        EXPECT_EQ(dictionaries.table<tyr::formalism::ObjectView>().size(), fields.size());
        if (!fields.empty())
        {
            EXPECT_EQ(rows[0].as_object().at("values").as_array()[0].as_string(), "o0");
        }
    }
}

TEST(TyrSerialization, ProjectionReplacesFieldsBeforeCollectingDescendants)
{
    auto repository = tyr::formalism::Repository();
    const auto binding = make_atom(repository, "truck").row();
    auto dictionaries = ygg::serialization::Dictionaries {};
    size_t calls = 0;
    dictionaries.register_table<tyr::formalism::PredicateRowView<tyr::formalism::FluentTag>>("bindings",
                                                                                             "b",
                                                                                             std::nullopt,
                                                                                             [&](auto& ar, const auto& value)
                                                                                             {
                                                                                                 ++calls;
                                                                                                 ar.field("predicate_name", value.relation().name());
                                                                                                 ar.field("arguments",
                                                                                                          value.template resolve<tyr::formalism::Object>());
                                                                                                 ar.field("text", ygg::to_string(value));
                                                                                             });
    dictionaries.register_table<tyr::formalism::PredicateView<tyr::formalism::FluentTag>>("predicates", "p");
    dictionaries.register_table<tyr::formalism::ObjectView>("objects", "o");

    EXPECT_EQ(dictionaries.serialize(binding).as_string(), "b0");
    EXPECT_EQ(dictionaries.serialize(binding).as_string(), "b0");
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(dictionaries.table<tyr::formalism::PredicateRowView<tyr::formalism::FluentTag>>()[0].as_object(),
              (boost::json::object { { "predicate_name", "at" }, { "arguments", boost::json::array { "o0" } }, { "text", ygg::to_string(binding) } }));
    EXPECT_TRUE(dictionaries.table<tyr::formalism::PredicateView<tyr::formalism::FluentTag>>().empty());
    EXPECT_EQ(dictionaries.table<tyr::formalism::ObjectView>()[0].as_object().at("name").as_string(), "truck");
}

TEST(TyrSerialization, UnregisteredEntitiesFailAndNativeViewIdentityIsPreserved)
{
    auto first_repository = tyr::formalism::Repository();
    auto second_repository = tyr::formalism::Repository();
    const auto first = make_atom(first_repository, "truck");
    const auto second = make_atom(second_repository, "truck");
    ASSERT_EQ(first.index(), second.index());
    ASSERT_NE(first.context().layer(), second.context().layer());
    for (const bool nested : { false, true })
    {
        auto incomplete = ygg::serialization::Dictionaries {};
        if (nested)
            incomplete.register_table<tyr::formalism::AtomView<GroundTag, tyr::formalism::FluentTag>>("atoms", "a");
        try
        {
            incomplete.serialize(first);
            FAIL() << "Unregistered entity did not fail";
        }
        catch (const std::invalid_argument& error)
        {
            const auto message = std::string(error.what());
            EXPECT_TRUE(message.starts_with("Unregistered serialization type: "));
            EXPECT_NE(message.find(nested ? "key<" : "Atom"), std::string::npos) << message;
        }
        EXPECT_THROW(incomplete.serialize(first), std::logic_error);
        EXPECT_THROW(incomplete.tables(), std::logic_error);
    }

    auto dictionaries = ygg::serialization::Dictionaries {};
    dictionaries.register_table<tyr::formalism::AtomView<GroundTag, tyr::formalism::FluentTag>>("atoms", "a", urd::Store<urd::sequence<std::string>> {});
    EXPECT_EQ(dictionaries.serialize(first).as_string(), "a0");
    EXPECT_EQ(dictionaries.serialize(second).as_string(), "a1");
    EXPECT_EQ((dictionaries.table<tyr::formalism::AtomView<GroundTag, tyr::formalism::FluentTag>>().size()), 2);
}

TEST(TyrSerialization, FdrNoneRetainsItsVariableAndZeroValue)
{
    auto repository = tyr::formalism::Repository();
    const auto atom = make_atom(repository, "truck");
    auto variable_data = urd::data<tyr::formalism::FDRVariable<tyr::formalism::FluentTag>> {};
    variable_data.atoms.push_back(atom.index());
    const auto variable = repository.insert(variable_data).first;
    const auto fact_data = urd::data<tyr::formalism::FDRFact<tyr::formalism::FluentTag>>(variable.index(), tyr::formalism::FDRValue::none());
    const auto fact = urd::resolve(fact_data, repository);
    ASSERT_FALSE(fact.atom().has_value());
    auto dictionaries = ygg::serialization::Dictionaries {};
    dictionaries.register_table<tyr::formalism::FDRFactView<tyr::formalism::FluentTag>>("facts", "f");
    dictionaries.register_table<tyr::formalism::FDRVariableView<tyr::formalism::FluentTag>>("variables", "v");
    dictionaries.register_table<tyr::formalism::AtomView<GroundTag, tyr::formalism::FluentTag>>("atoms", "a", urd::Store<urd::sequence<std::string>> {});
    EXPECT_EQ(dictionaries.serialize(fact).as_string(), "f0");
    const auto row = dictionaries.table<tyr::formalism::FDRFactView<tyr::formalism::FluentTag>>()[0].as_object();
    EXPECT_EQ(row.at("variable").as_string(), "v0");
    EXPECT_EQ(row.at("value").as_uint64(), 0);
    EXPECT_EQ(dictionaries.table<tyr::formalism::FDRVariableView<tyr::formalism::FluentTag>>().size(), 1);
}

TEST(TyrSerialization, ExpressionsKeepConstantsInline)
{
    using Binary = tyr::formalism::BinaryOperator<LiftedTag, tyr::formalism::ArithmeticOperatorKind>;
    using BinaryView = urd::index_view<Binary, tyr::formalism::Repository>;
    auto repository = tyr::formalism::Repository();
    const auto constant = tyr::formalism::FunctionExpression<LiftedTag>(static_cast<ygg::float_t>(3));
    auto binary_data = urd::data<Binary>(tyr::formalism::ArithmeticOperatorKind::Sub, constant, constant);
    const auto binary = repository.insert(binary_data).first;
    auto dictionaries = ygg::serialization::Dictionaries {};
    dictionaries.register_table<BinaryView>("binary_operators", "b");

    EXPECT_EQ(dictionaries.serialize(binary).as_string(), "b0");
    const auto operators = dictionaries.table<BinaryView>();
    ASSERT_EQ(operators.size(), 1);
    EXPECT_EQ(operators[0].as_object().at("left_operand"), 3.0);
    EXPECT_EQ(operators[0].as_object().at("right_operand"), 3.0);
    EXPECT_EQ(operators[0].as_object().at("operation").as_string(), "-");
}

TEST(TyrSerialization, EnumsUseNativeText)
{
    auto dictionaries = ygg::serialization::Dictionaries {};
    EXPECT_EQ(dictionaries.serialize(tyr::formalism::ArithmeticOperatorKind::Sub).as_string(), "-");
    EXPECT_EQ(dictionaries.serialize(tyr::formalism::BooleanOperatorKind::Ne).as_string(), "!=");
    EXPECT_EQ(dictionaries.serialize(tyr::formalism::NumericEffectOperatorKind::Increase).as_string(), "increase");
    EXPECT_EQ(dictionaries.serialize(tyr::formalism::OptimizationDirection::Minimize).as_string(), "minimize");
    EXPECT_TRUE(dictionaries.tables().empty());
}

TEST(TyrSerialization, RegistrationRequiresUniqueNamesPrefixesAndPrecedesSerialization)
{
    auto dictionaries = ygg::serialization::Dictionaries {};
    EXPECT_THROW(dictionaries.register_table<tyr::formalism::ObjectView>("", "o"), std::invalid_argument);
    EXPECT_THROW(dictionaries.register_table<tyr::formalism::ObjectView>("objects", ""), std::invalid_argument);
    EXPECT_THROW(dictionaries.register_table<tyr::formalism::ObjectView>("objects", "o1"), std::invalid_argument);
    dictionaries.register_table<tyr::formalism::ObjectView>("objects", "o");
    EXPECT_THROW(dictionaries.register_table<tyr::formalism::ObjectView>("other", "x"), std::invalid_argument);
    EXPECT_THROW(dictionaries.register_table<tyr::formalism::PredicateView<tyr::formalism::FluentTag>>("objects", "p"), std::invalid_argument);
    EXPECT_THROW(dictionaries.register_table<tyr::formalism::PredicateView<tyr::formalism::FluentTag>>("predicates", "o"), std::invalid_argument);
    auto repository = tyr::formalism::Repository();
    dictionaries.serialize(make_atom(repository, "truck").row().template resolve<tyr::formalism::Object>()[0]);
    EXPECT_THROW(dictionaries.register_table<tyr::formalism::PredicateView<tyr::formalism::FluentTag>>("predicates", "p"), std::logic_error);
}

}
}
