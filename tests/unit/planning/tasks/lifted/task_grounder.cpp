// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/parser.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vector>

namespace tyr::tests::planning_task_grounder
{
namespace
{
std::filesystem::path benchmark(const std::string& family, const std::string& domain)
{ return std::filesystem::path(BENCHMARKS_DIR) / family / "tests" / domain; }

/// The number of choices of a ground task's actions of environment E (each of their records: a oneof, or a probabilistic
/// effect with as many probabilities as outcomes).
/// The actions of environment E among `actions` (ActionVariants).
template<tyr::TaskKind T, tyr::EnvironmentTag E>
std::vector<tyr::formalism::ActionView<T, E>> actions_of(const auto& actions)
{
    auto result = std::vector<tyr::formalism::ActionView<T, E>> {};
    for (const auto action : actions)
    {
        const auto variant = action.variant();
        if (const auto* concrete = std::get_if<tyr::formalism::ActionView<T, E>>(&variant))
            result.push_back(*concrete);
    }
    return result;
}

template<tyr::EnvironmentTag E>
std::size_t ground_choices(const std::string& family, const std::string& name)
{
    const auto domain = benchmark(family, name);
    auto parser = tyr::formalism::Parser(domain / "domain.pddl");
    const auto lifted = tyr::planning::Task<tyr::LiftedTag>::create(parser.parse_task(domain / "test-1.pddl"));
    const auto ground = lifted->instantiate_ground_task().task;
    EXPECT_TRUE(ground);
    if (!ground)
        return 0;

    auto count = std::size_t { 0 };
    for (const auto action : actions_of<tyr::GroundTag, E>(ground->task().ground_actions()))
        for (const auto choice : action.choices())
        {
            ++count;
            if constexpr (std::same_as<E, tyr::ProbabilisticTag>)
            {
                EXPECT_EQ(choice.probabilities().size(), choice.outcomes().size());
            }
        }
    return count;
}

/// Grounding keeps every choice of nature: a oneof's outcomes, a probabilistic effect's with their probabilities.
TEST(TyrTests, TaskGrounderGroundsOneOfChoices) { EXPECT_GT(ground_choices<tyr::NondeterministicTag>("nondeterministic", "ipc2008-faults"), 0); }

TEST(TyrTests, TaskGrounderGroundsProbabilisticChoices) { EXPECT_GT(ground_choices<tyr::ProbabilisticTag>("probabilistic", "ippc2004-bw-nc-pc-nr"), 0); }

/// A task whose choices nest both ways: a probabilistic effect in a oneof outcome, and a oneof in a probabilistic outcome
/// under a forall and when (loki's normal form flattens only nests of one kind).
constexpr const char* mixed_domain = "mixed/domain.pddl";  // under task_fixture

constexpr const char* mixed_problem = "mixed/mixed-1.pddl";  // under task_fixture

/// Nested choices are translated scoped into the choices that hold them and grounded per binding of their variables.
TEST(TyrTests, TaskGrounderGroundsNestedChoices)
{
    auto parser = tyr::formalism::Parser(task_fixture(mixed_domain));
    const auto lifted = tyr::planning::Task<tyr::LiftedTag>::create(parser.parse_task(task_fixture(mixed_problem)));
    // Both kinds of choice: a general action, its choices ChoiceVariants (a oneof here, each outcome nesting a
    // probabilistic effect).
    using OneOf = tyr::formalism::OneOfEffectView<tyr::LiftedTag, tyr::GeneralTag>;
    using GroundOneOf = tyr::formalism::OneOfEffectView<tyr::GroundTag, tyr::GeneralTag>;
    using GroundProbabilistic = tyr::formalism::ProbabilisticEffectView<tyr::GroundTag, tyr::GeneralTag>;
    const auto actions = actions_of<tyr::LiftedTag, tyr::GeneralTag>(lifted->domain().domain().actions());
    ASSERT_EQ(actions.size(), 1);
    const auto action = actions[0];
    ASSERT_EQ(action.choices().size(), 1);
    const auto outcomes = std::get<OneOf>(action.choices()[0]).outcomes();
    ASSERT_EQ(outcomes.size(), 2);
    EXPECT_EQ(outcomes[0].choices().size(), 1);
    EXPECT_EQ(outcomes[1].choices().size(), 1);

    const auto ground = lifted->instantiate_ground_task().task;
    ASSERT_TRUE(ground);
    const auto ground_actions = actions_of<tyr::GroundTag, tyr::GeneralTag>(ground->task().ground_actions());
    ASSERT_EQ(ground_actions.size(), 2);
    for (const auto ground_action : ground_actions)
    {
        ASSERT_EQ(ground_action.choices().size(), 1);
        const auto ground_outcomes = std::get<GroundOneOf>(ground_action.choices()[0]).outcomes();
        ASSERT_EQ(ground_outcomes.size(), 2);
        // The first outcome: (q ?x) and a probabilistic effect of two outcomes.
        EXPECT_EQ(ground_outcomes[0].effects().size(), 1);
        ASSERT_EQ(ground_outcomes[0].choices().size(), 1);
        EXPECT_EQ(std::get<GroundProbabilistic>(ground_outcomes[0].choices()[0]).probabilities().size(), 2);
        // The second outcome: one probabilistic effect per binding of ?y, its nonempty outcome a oneof.
        ASSERT_EQ(ground_outcomes[1].choices().size(), 2);
        for (const auto element : ground_outcomes[1].choices())
        {
            const auto per_block = std::get<GroundProbabilistic>(element);
            ASSERT_EQ(per_block.outcomes().size(), 2);
            EXPECT_EQ(per_block.probabilities().size(), 2);
            auto nested_oneofs = std::size_t { 0 };
            for (const auto outcome : per_block.outcomes())
                for (const auto nested : outcome.choices())
                {
                    ++nested_oneofs;
                    EXPECT_EQ(std::get<GroundOneOf>(nested).outcomes().size(), 2);
                }
            EXPECT_EQ(nested_oneofs, 1);
        }
    }
}

/// A timed initial literal makes (at a q) true whatever the balance of "an agent is at one place": a's group is split into
/// one variable per atom, b's group stays.
TEST(TyrTests, TaskGrounderSplitsGroupsTimedLiteralsAddTo)
{
    auto parser = tyr::formalism::Parser(task_fixture("timed-mutex/domain.pddl"));
    const auto lifted = tyr::planning::Task<tyr::LiftedTag>::create(parser.parse_task(task_fixture("timed-mutex/timed-mutex-1.pddl")));
    const auto ground = lifted->instantiate_ground_task().task;
    ASSERT_TRUE(ground);
    auto sizes = urd::Store<urd::sequence<std::size_t>> {};
    for (const auto variable : std::as_const(*ground->fdr_context()).variables())
        sizes.push_back(variable.atoms().size());
    std::ranges::sort(sizes);
    EXPECT_EQ(sizes, (urd::Store<urd::sequence<std::size_t>> { 1, 1, 2 }));
}
}  // namespace
}  // namespace tyr::tests::planning_task_grounder
