// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/parser.hpp"

#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/initial_outcome_view.hpp"
#include "tyr/formalism/planning/multi_constraint_view.hpp"
#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <gtest/gtest.h>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace tyr::tests::planning_parser
{
namespace
{
std::filesystem::path benchmark(const std::string& family, const std::string& domain)
{ return std::filesystem::path(BENCHMARKS_DIR) / family / "tests" / domain; }

/// A task of the classical tests parses.
TEST(TyrTests, ParserTranslatesAClassicalTask)
{
    const auto domain = benchmark("classical", "gripper");
    auto parser = tyr::formalism::Parser(domain / "domain.pddl");
    EXPECT_NO_THROW(static_cast<void>(parser.parse_task(domain / "test-1.pddl")));
}

/// A durative action becomes a DurativeAction (of the environment its effects need, here deterministic) whose start is an
/// action: its condition and effects are those at its start. The domain's actions are its ActionVariants.
TEST(TyrTests, ParserTranslatesDurativeActions)
{
    const auto domain = benchmark("temporal", "ipc2002-depots-time-simple-automatic");
    auto parser = tyr::formalism::Parser(domain / "domain.pddl");
    EXPECT_NO_THROW(static_cast<void>(parser.parse_task(domain / "test-1.pddl")));
    const auto domain_view = parser.domain().domain();
    const auto durative_actions = domain_view.durative_actions<tyr::DeterministicTag>();
    ASSERT_FALSE(durative_actions.empty());
    // Every action is a durative action: no instantaneous one, each listed among the actions as an ActionVariant.
    EXPECT_TRUE(domain_view.actions<tyr::DeterministicTag>().empty());
    EXPECT_EQ(durative_actions.size(), domain_view.actions().size());
    auto ending = 0;
    for (const auto durative_action : durative_actions)
        ending += durative_action.end_effects().empty() ? 0 : 1;
    // Drive, drop and load have effects at their end (lift and unload only at their start).
    EXPECT_EQ(ending, 3);
}

/// ?duration in an effect and in a duration constraint's bound: rovers-metric-time parses; its recharge increases the
/// energy at its end by an expression reading ?duration.
TEST(TyrTests, ParserTranslatesDurationInEffects)
{
    const auto domain = benchmark("temporal", "ipc2006-rovers-metric-time");
    auto parser = tyr::formalism::Parser(domain / "domain.pddl");
    EXPECT_NO_THROW(static_cast<void>(parser.parse_task(domain / "test-1.pddl")));
    auto end_numeric_effects = std::size_t { 0 };
    tyr::formalism::for_each_durative_action(parser.domain().domain(),
                                             [&](auto durative_action)
                                             {
                                                 for (const auto effect : durative_action.end_effects())
                                                     end_numeric_effects += effect.effect().numeric_effects().size();
                                             });
    EXPECT_EQ(end_numeric_effects, 1);
}

/// A when whose condition is at the start and whose effect is at the end is a timed effect of the durative action, its
/// start part beside it.
TEST(TyrTests, ParserTranslatesTimedWhens)
{
    const auto fixture = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/durations";
    auto parser = tyr::formalism::Parser(fixture / "domain_timed_when.pddl");
    auto timed = std::size_t { 0 };
    tyr::formalism::for_each_durative_action(parser.domain().domain(),
                                             [&](auto part)
                                             {
                                                 timed += part.timed_effects().size();
                                                 EXPECT_EQ(part.timed_effects().size(), part.timed_effect_start_conditions().size());
                                                 EXPECT_EQ(part.timed_effects().size(), part.timed_effect_over_all_conditions().size());
                                             });
    EXPECT_EQ(timed, 1);
}

/// A strict duration bound (< or >) becomes a strict bound of the durative action; a != is split by loki into its < and >
/// variants, two actions of one name.
TEST(TyrTests, ParserTranslatesStrictDurationBounds)
{
    const auto fixture = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/strict_duration";
    const auto bounds = [](const tyr::formalism::Parser& parser)
    {
        auto result = std::array<std::size_t, 4> {};
        tyr::formalism::for_each_durative_action(parser.domain().domain(),
                                                 [&](auto durative_action)
                                                 {
                                                     result[0] += durative_action.min_durations().size();
                                                     result[1] += durative_action.strict_min_durations().size();
                                                     result[2] += durative_action.max_durations().size();
                                                     result[3] += durative_action.strict_max_durations().size();
                                                 });
        return result;
    };
    EXPECT_EQ(bounds(tyr::formalism::Parser(fixture / "domain_greater.pddl")), (std::array<std::size_t, 4> { 0, 1, 0, 0 }));
    EXPECT_EQ(bounds(tyr::formalism::Parser(fixture / "domain_less.pddl")), (std::array<std::size_t, 4> { 1, 0, 0, 1 }));
    const auto not_equal = tyr::formalism::Parser(fixture / "domain_not_equal.pddl");
    EXPECT_EQ(not_equal.domain().domain().actions().size(), 2);
    EXPECT_EQ(bounds(not_equal), (std::array<std::size_t, 4> { 2, 1, 2, 1 }));
}

/// An initial value given by an expression reaches tyr as a number: loki evaluates it, reading the other initial values
/// (here the static capacity: 2 * (4 + 1)).
TEST(TyrTests, ParserReadsInitialValuesGivenByExpressions)
{
    const auto fixture = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/initial-values";
    auto parser = tyr::formalism::Parser(fixture / "domain.pddl");
    const auto task = parser.parse_task(fixture / "initial-values-1.pddl");
    auto values = std::vector<std::pair<std::string, double>>();
    for (const auto value : task.task().template fterm_values<tyr::formalism::FluentTag>())
        values.emplace_back(value.fterm().function().name().str(), value.value());
    for (const auto value : task.task().template fterm_values<tyr::formalism::StaticTag>())
        values.emplace_back(value.fterm().function().name().str(), value.value());
    std::ranges::sort(values);
    EXPECT_EQ(values, (std::vector<std::pair<std::string, double>> { { "capacity", 4 }, { "fuel", 10 } }));
}

/// The choices of a domain's actions: their number, and the sum of the probabilities of each (0 for a oneof).
struct Choices
{
    std::size_t count = 0;
    std::vector<double> probability_sums;
};

Choices choices_of(const tyr::formalism::Parser& parser)
{
    auto result = Choices();
    tyr::formalism::for_each_action(parser.domain().domain(),
                                    [&]<typename A>(A action)
                                    {
                                        if constexpr (tyr::formalism::has_nature_choices<typename urd::view_kind<A>::type>)
                                            for (const auto element : action.choices())
                                                urd::visit_view(element,
                                                                [&]<typename C>(C choice)
                                                                {
                                                                    ++result.count;
                                                                    auto sum = 0.0;
                                                                    if constexpr (tyr::formalism::is_probabilistic_effect_record<typename urd::view_kind<C>::type>)
                                                                        for (const auto probability : choice.probabilities())
                                                                            sum += probability;
                                                                    result.probability_sums.push_back(sum);
                                                                });
                                    });
    return result;
}

/// A oneof effect becomes a choice without probabilities.
TEST(TyrTests, ParserTranslatesOneOfEffectsIntoChoices)
{
    const auto domain = benchmark("nondeterministic", "ipc2008-faults");
    auto parser = tyr::formalism::Parser(domain / "domain.pddl");
    EXPECT_NO_THROW(static_cast<void>(parser.parse_task(domain / "test-1.pddl")));
    const auto choices = choices_of(parser);
    EXPECT_GT(choices.count, 0);
    for (const auto sum : choices.probability_sums)
        EXPECT_EQ(sum, 0.0);
}

/// A probabilistic effect becomes a choice whose probabilities add up to 1 (loki's normal form adds the empty outcome).
TEST(TyrTests, ParserTranslatesProbabilisticEffectsIntoChoices)
{
    const auto domain = benchmark("probabilistic", "ippc2004-bw-nc-pc-nr");
    auto parser = tyr::formalism::Parser(domain / "domain.pddl");
    EXPECT_NO_THROW(static_cast<void>(parser.parse_task(domain / "test-1.pddl")));
    const auto choices = choices_of(parser);
    EXPECT_GT(choices.count, 0);
    for (const auto sum : choices.probability_sums)
        EXPECT_NEAR(sum, 1.0, 1e-9);
}

/// PDDL 3: a domain's and a task's constraints are kept (a top-level conjunction split into its conjuncts), each goal
/// description a derived atom of its own (with its axioms), the goal preferences as constraints, the precondition
/// preference on its action, the named preferences on the task, and is-violated in the metric.
TEST(TyrTests, ParserTranslatesConstraintsAndPreferences)
{
    const auto fixture = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/pddl3";
    auto parser = tyr::formalism::Parser(fixture / "domain_basic.pddl");
    const auto task = parser.parse_task(fixture / "basic-1.pddl");
    const auto domain = parser.domain().domain();
    EXPECT_EQ(domain.constraints().size(), 3);
    auto preconditions = std::size_t { 0 };
    tyr::formalism::for_each_action(domain, [&](auto action) { preconditions += action.preferences().size(); });
    EXPECT_EQ(preconditions, 1);
    // Its three constraints, then its two goal preferences (each (preference name (at end condition))).
    EXPECT_EQ(task.task().constraints().size(), 5);
    EXPECT_EQ(task.task().preferences().size(), 4);
    for (const auto constraint : domain.constraints())
        EXPECT_FALSE((std::holds_alternative<tyr::formalism::MultiConstraintView<LiftedTag, tyr::formalism::AndTag>>(constraint)));
    EXPECT_TRUE(task.task().metric().has_value());
}

/// PPDDL: a task's probabilistic initial effects are its initial outcomes (each effect's, their probabilities summing to
/// 1); its goal reward is kept.
TEST(TyrTests, ParserTranslatesInitialOutcomesAndGoalRewards)
{
    const auto fixture = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/ppddl";
    auto initial = tyr::formalism::Parser(fixture / "domain_initial.pddl");
    const auto task = initial.parse_task(fixture / "initial-1.pddl");
    auto sums = std::vector<double>(2, 0.0);
    for (const auto outcome : task.task().initial_outcomes())
        sums.at(outcome.choice()) += outcome.probability();
    EXPECT_NEAR(sums[0], 1.0, 1e-9);
    EXPECT_NEAR(sums[1], 1.0, 1e-9);
    EXPECT_EQ(task.task().initial_outcomes().size(), 5);
    auto rewards = tyr::formalism::Parser(fixture / "domain_rewards.pddl");
    const auto rewarded = rewards.parse_task(fixture / "rewards-1.pddl");
    ASSERT_TRUE(rewarded.task().goal_reward().has_value());
    EXPECT_EQ(rewarded.task().goal_reward().value(), 500);
}
}  // namespace
}  // namespace tyr::tests::planning_parser
