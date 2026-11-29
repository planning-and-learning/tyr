// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/parser.hpp"

#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/choice_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/temporal_part_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <gtest/gtest.h>
#include <stdexcept>
#include <string>
#include <utility>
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

/// A durative action becomes an action with a temporal part: its condition and effects are those at its start.
TEST(TyrTests, ParserTranslatesDurativeActions)
{
    const auto domain = benchmark("temporal", "ipc2002-depots-time-simple-automatic");
    auto parser = tyr::formalism::Parser(domain / "domain.pddl");
    EXPECT_NO_THROW(static_cast<void>(parser.parse_task(domain / "test-1.pddl")));
    const auto actions = parser.domain().domain().actions();
    ASSERT_FALSE(actions.empty());
    auto ending = 0;
    for (const auto action : actions)
    {
        const auto temporal_part = action.temporal_part();
        if (!temporal_part.has_value())
        {
            ADD_FAILURE() << "an instantaneous action in a domain of durative actions";
            continue;
        }
        ending += temporal_part->end_effects().empty() ? 0 : 1;
    }
    // Drive, drop and load have effects at their end (lift and unload only at their start).
    EXPECT_EQ(ending, 3);
}

/// What tyr does not support yet is rejected, not dropped: ?duration in an effect (it would have to be the duration
/// fixed at the start).
TEST(TyrTests, ParserRejectsDurationInEffects)
{ EXPECT_THROW(tyr::formalism::Parser(benchmark("temporal", "ipc2006-rovers-metric-time") / "domain.pddl"), std::invalid_argument); }

/// A strict duration bound (< or >) becomes a strict bound of the temporal part; a != is split by loki into its < and >
/// variants, two actions of one name.
TEST(TyrTests, ParserTranslatesStrictDurationBounds)
{
    const auto fixture = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/strict_duration";
    const auto bounds = [](const tyr::formalism::Parser& parser)
    {
        auto result = std::array<std::size_t, 4> {};
        for (const auto action : parser.domain().domain().actions())
        {
            const auto temporal_part = action.temporal_part();
            if (!temporal_part.has_value())
                continue;
            result[0] += temporal_part->min_durations().size();
            result[1] += temporal_part->strict_min_durations().size();
            result[2] += temporal_part->max_durations().size();
            result[3] += temporal_part->strict_max_durations().size();
        }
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
    for (const auto action : parser.domain().domain().actions())
        for (const auto choice : action.choices())
        {
            ++result.count;
            auto sum = 0.0;
            for (const auto probability : choice.probabilities())
                sum += probability;
            result.probability_sums.push_back(sum);
        }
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
}  // namespace
}  // namespace tyr::tests::planning_parser
