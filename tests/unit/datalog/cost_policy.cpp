// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/cost_buckets.hpp"
#include "tyr/datalog/lifted/rule_instance.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_data.hpp"
#include "tyr/formalism/conjunctive_condition_data.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/rule_data.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/object_data.hpp"
#include "tyr/formalism/predicate_data.hpp"

#include <gtest/gtest.h>
#include <string>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/memory.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_data.hpp>

namespace tyr::tests
{
namespace
{
struct RuleBindingFixture
{
    tyr::formalism::RuleView<LiftedTag> rule;
    tyr::formalism::RuleRowView binding;
};

/// A worker's grounding state: its builder and its (empty) binding, which a lifted rule instance grounds through.
struct Worker
{
    tyr::formalism::Builder builder;
    urd::Store<urd::sequence<urd::index<tyr::formalism::Object>>, urd::flat> objects;
    tyr::formalism::GroundingContext<tyr::formalism::Builder, tyr::formalism::Repository> grounder;

    explicit Worker(tyr::formalism::Repository& repository) : builder(), objects(), grounder(builder, repository, objects) {}
};

RuleBindingFixture make_nullary_rule_binding(tyr::formalism::Repository& repository)
{
    auto predicate_builder = urd::data<tyr::formalism::Predicate<tyr::formalism::FluentTag>>();
    predicate_builder.name = "p";
    predicate_builder.arity = 0;
    const auto [predicate, predicate_success] = repository.insert(predicate_builder);
    EXPECT_TRUE(predicate_success);

    auto atom_builder = urd::data<tyr::formalism::Atom<LiftedTag, tyr::formalism::FluentTag>>();
    atom_builder.predicate = predicate.index();
    const auto [atom, atom_success] = repository.insert(atom_builder);
    EXPECT_TRUE(atom_success);

    auto condition_builder = urd::data<tyr::formalism::ConjunctiveCondition<LiftedTag>>();
    const auto [condition, condition_success] = repository.insert(condition_builder);
    EXPECT_TRUE(condition_success);

    auto rule_builder = urd::data<tyr::formalism::Rule<LiftedTag>>();
    rule_builder.body = condition.index();
    rule_builder.fluent_heads.push_back(atom.index());
    const auto [rule, rule_success] = repository.insert(rule_builder);
    EXPECT_TRUE(rule_success);

    auto binding_builder = urd::data<ygg::Row<tyr::formalism::Rule<LiftedTag>>>();
    binding_builder.relation = rule.index();
    const auto [binding, binding_success] = repository.insert(binding_builder);
    EXPECT_TRUE(binding_success);

    return { rule, binding };
}
}

TEST(TyrDatalogCostPolicyTest, CostBucketsRecycleNodesAndRetainTables)
{
    auto repository = tyr::formalism::Repository();
    const auto fixture = make_nullary_rule_binding(repository);
    auto predicate_data = urd::data<ygg::Row<tyr::formalism::Predicate<tyr::formalism::FluentTag>>> {};
    predicate_data.relation = fixture.rule.fluent_heads().front().predicate().index();
    const auto predicate = repository.insert(predicate_data).first;
    auto buckets = tyr::datalog::CostBuckets {};

    EXPECT_TRUE(buckets.insert(3, predicate.index()));
    EXPECT_FALSE(buckets.insert(3, predicate.index()));
    EXPECT_EQ(buckets.min_cost(), 3);

    const auto* address = &buckets.at(3);
    const auto predicate_capacity = urd::memory_usage(buckets.at(3).predicate.get<tyr::formalism::FluentTag>());
    EXPECT_TRUE(buckets.erase(3));
    EXPECT_TRUE(buckets.is_empty());
    EXPECT_FALSE(buckets.erase(3));

    EXPECT_TRUE(buckets.insert(5, predicate.index()));
    auto& bucket = buckets.at(5);
    EXPECT_EQ(&bucket, address);
    EXPECT_EQ(urd::memory_usage(bucket.predicate.get<tyr::formalism::FluentTag>()), predicate_capacity);
    bucket.predicate.clear();
    EXPECT_TRUE(buckets.erase(5));

    buckets.insert(7, predicate.index());
    EXPECT_EQ(buckets.min_cost(), 7);
    buckets.clear();
    EXPECT_TRUE(buckets.is_empty());

    buckets.insert(1, predicate.index());
    EXPECT_TRUE(buckets.erase(1, predicate.index()));
    EXPECT_TRUE(buckets.is_empty());
    EXPECT_FALSE(buckets.erase(1, predicate.index()));
    EXPECT_TRUE(buckets.insert(1, predicate.index()));
}

TEST(TyrDatalogCostPolicyTest, AnnotationStoresCost)
{
    const auto annotation = tyr::datalog::Annotation<GroundTag>(tyr::datalog::BaseAnnotation(static_cast<tyr::datalog::Cost>(7.5)));

    EXPECT_DOUBLE_EQ(tyr::datalog::cost(annotation), 7.5);
}

TEST(TyrDatalogCostPolicyTest, RuleCostPolicyDefaultsToZero)
{
    auto repository = tyr::formalism::Repository();
    const auto fixture = make_nullary_rule_binding(repository);

    auto worker = Worker(repository);
    const auto instance = tyr::datalog::RuleInstance<LiftedTag>(fixture.rule, worker.grounder);
    const auto policy = tyr::datalog::RuleCostPolicy();

    EXPECT_EQ(policy.cost(instance), 0);
}

TEST(TyrDatalogCostPolicyTest, RuleCostOverridePolicyLiftedDefaultsToZero)
{
    auto repository = tyr::formalism::Repository();
    const auto fixture = make_nullary_rule_binding(repository);

    auto worker = Worker(repository);
    const auto instance = tyr::datalog::RuleInstance<LiftedTag>(fixture.rule, worker.grounder);
    const auto policy = tyr::datalog::RuleCostOverridePolicy<LiftedTag>();

    EXPECT_EQ(policy.cost(instance), 0);
}

TEST(TyrDatalogCostPolicyTest, RuleCostOverridePolicyLiftedUsesExactOverride)
{
    auto repository = tyr::formalism::Repository();
    const auto fixture = make_nullary_rule_binding(repository);

    auto worker = Worker(repository);
    const auto instance = tyr::datalog::RuleInstance<LiftedTag>(fixture.rule, worker.grounder);
    auto policy = tyr::datalog::RuleCostOverridePolicy<LiftedTag>();
    policy.set_cost(fixture.binding.index(), 3);

    EXPECT_EQ(policy.cost(instance), 3);
}

}
